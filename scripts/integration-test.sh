#!/usr/bin/env bash
# End-to-end smoke test against the real docker-compose stack (project "chesstrain-it").
# Uses its own temp env file and compose override, a free host port (APP_PORT, default 18080)
# and never touches your .env or the default stack. Does not call chess.com.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PORT="${APP_PORT:-18080}"
BASE="http://127.0.0.1:$PORT"
PROJECT=chesstrain-it
TMP=""

cleanup() {
    dc down -v >/dev/null 2>&1 || true
    [ -z "$TMP" ] || rm -rf "$TMP"
}
trap cleanup EXIT
TMP="$(mktemp -d)"

cat >"$TMP/env" <<ENV
APP_PASSWORD=itpass
POSTGRES_USER=chess
POSTGRES_PASSWORD=itdbpass
POSTGRES_DB=chesstrain
APP_PORT=$PORT
ENV
# Point the app's env_file at the temp env instead of the repo's .env (db gets its values by
# interpolation from --env-file).
cat >"$TMP/override.yml" <<YML
services:
  app:
    env_file: !override
      - $TMP/env
YML

dc() { docker compose -p "$PROJECT" --env-file "$TMP/env" -f "$ROOT/docker-compose.yml" -f "$TMP/override.yml" "$@"; }

FAILED=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1 ($2)"; FAILED=1; }
expect() { # name expected actual
    if [ "$2" = "$3" ]; then pass "$1"; else fail "$1" "expected $2, got $3"; fi
}
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }

start_stack() {
    if ! dc up -d --build >"$TMP/up.log" 2>&1; then
        echo "docker compose up failed:" >&2
        tail -n 60 "$TMP/up.log" >&2
        exit 1
    fi
    for _ in $(seq 1 90); do
        [ "$(code "$BASE/api/health" || true)" = 200 ] && return 0
        sleep 1
    done
    echo "app did not become healthy" >&2
    dc logs app >&2 || true
    exit 1
}

dc down -v >/dev/null 2>&1 || true
start_stack

# 1. Unauthenticated API access is rejected.
expect "1. GET /api/games without login -> 401" 401 "$(code "$BASE/api/games" || true)"

# 2. Rate limit: 5 wrong attempts get 401, the 6th gets 429.
for i in 1 2 3 4 5; do
    expect "2.$i wrong login $i -> 401" 401 \
        "$(code -X POST -H 'Content-Type: application/json' -d '{"password":"wrong"}' "$BASE/api/login" || true)"
done
last="$(code -X POST -H 'Content-Type: application/json' -d '{"password":"wrong"}' "$BASE/api/login" || true)"
expect "2. 6th wrong login -> 429" 429 "$last"

# 3. Fresh stack (new in-memory limiter) so we do not have to wait out the 60 s window.
dc down -v >/dev/null 2>&1
start_stack
JAR="$TMP/cookies"
sid() { awk '$6 == "JSESSIONID" { print $7 }' "$JAR"; }
code -c "$JAR" "$BASE/api/session" >/dev/null || true  # session id handed out before login
before="$(sid)"
expect "3a. correct login -> 200" 200 \
    "$(code -b "$JAR" -c "$JAR" -X POST -H 'Content-Type: application/json' -d '{"password":"itpass"}' "$BASE/api/login" || true)"
after="$(sid)"
if [ -n "$before" ] && [ -n "$after" ] && [ "$before" != "$after" ]; then
    pass "3a'. login issues a new session id"
else
    fail "3a'. login issues a new session id" "before=$before after=$after"
fi
expect "3b. cookie works for GET /api/settings -> 200" 200 "$(code -b "$JAR" "$BASE/api/settings" || true)"
expect "3c. pre-login session id is not authenticated" 401 \
    "$(code -b "JSESSIONID=$before" "$BASE/api/settings" || true)"
expect "3d. app runs as uid 10001" 10001 "$(dc exec -T app id -u 2>/dev/null | tr -d '\r' || true)"
if dc exec -T db printenv APP_PASSWORD >/dev/null 2>&1; then
    fail "3e. db container has no APP_PASSWORD" "present"
else
    pass "3e. db container has no APP_PASSWORD"
fi

# 4. Invalid username is rejected.
expect "4. PUT /api/settings invalid username -> 400" 400 \
    "$(code -b "$JAR" -X PUT -H 'Content-Type: application/json' -d '{"username":"Bad Name!"}' "$BASE/api/settings" || true)"

# 5. SPA fallback serves the app shell.
page="$(curl -s -w '\n%{http_code}' "$BASE/repertoires" || true)"
expect "5a. GET /repertoires -> 200" 200 "${page##*$'\n'}"
if grep -q '<div id="root">' <<<"$page"; then pass "5b. HTML contains <div id=\"root\">"; else fail "5b. HTML contains root div" "missing"; fi
if curl -s -D - -o /dev/null "$BASE/repertoires" | grep -qi '^cache-control: no-cache'; then
    pass "5c. app shell is sent with Cache-Control: no-cache"
else
    fail "5c. app shell is sent with Cache-Control: no-cache" "header missing"
fi

# 6. Create a repertoire and add a move. PUT /api/settings only stores the name; importing
# chess.com games needs a separate explicit request, which this script never makes.
expect "6a. PUT /api/settings valid username -> 200" 200 \
    "$(code -b "$JAR" -X PUT -H 'Content-Type: application/json' -d '{"username":"it-user"}' "$BASE/api/settings" || true)"
rep="$(curl -s -b "$JAR" -X POST -H 'Content-Type: application/json' -d '{"name":"IT","color":"w"}' "$BASE/api/repertoires" || true)"
id="$(sed -n 's/.*"id" *: *\([0-9][0-9]*\).*/\1/p' <<<"$rep" | head -n1)"
if [ -z "$id" ]; then
    fail "6b. POST /api/repertoires returns id" "$rep"
else
    pass "6b. POST /api/repertoires returns id ($id)"
    expect "6c. POST move e2e4 -> 200" 200 \
        "$(code -b "$JAR" -X POST -H 'Content-Type: application/json' -d '{"parentId":null,"uci":"e2e4"}' "$BASE/api/repertoires/$id/moves" || true)"
fi

# 7. Logout drops the authentication and rotates the session id.
before="$(sid)"
expect "7a. POST /api/logout -> 200" 200 "$(code -b "$JAR" -c "$JAR" -X POST "$BASE/api/logout" || true)"
after="$(sid)"
if [ -n "$after" ] && [ "$before" != "$after" ]; then pass "7b. logout issues a new session id"; else fail "7b. logout issues a new session id" "before=$before after=$after"; fi
expect "7c. old session id is no longer authenticated" 401 "$(code -b "JSESSIONID=$before" "$BASE/api/settings" || true)"

if [ "$FAILED" = 0 ]; then echo "All integration assertions passed."; else echo "Some assertions FAILED." >&2; exit 1; fi
