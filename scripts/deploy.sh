#!/usr/bin/env bash
# One-command deploy on this machine: creates .env with generated passwords on the first run,
# then builds and (re)starts the stack and waits until the app answers.
# Safe to re-run: existing .env values and the database volume are kept.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

die() { echo "deploy: $*" >&2; exit 1; }

command -v docker >/dev/null || die "docker is not installed (https://docs.docker.com/engine/install/)"
docker compose version >/dev/null 2>&1 || die "the docker compose plugin is not installed"
docker info >/dev/null 2>&1 || die "cannot reach the docker daemon (is it running, and can this user use it?)"
command -v curl >/dev/null || die "curl is required to check that the app started"

secret() {
    if command -v openssl >/dev/null; then openssl rand -hex 24
    else head -c 24 /dev/urandom | od -An -tx1 | tr -d ' \n'; fi
}

# Value of KEY in .env (empty when missing).
env_get() { sed -n "s/^$1=//p" .env | tail -n 1; }

# Sets KEY to VALUE in .env, replacing an existing (empty) line or appending one.
env_set() {
    if grep -q "^$1=" .env; then
        local tmp; tmp="$(mktemp)"
        awk -v k="$1" -v v="$2" 'BEGIN { FS = OFS = "=" } $1 == k { print k "=" v; next } { print }' .env > "$tmp"
        cat "$tmp" > .env && rm -f "$tmp"
    else
        printf '%s=%s\n' "$1" "$2" >> .env
    fi
}

if [ ! -f .env ]; then
    cp .env.example .env
    echo "deploy: created .env from .env.example"
fi
chmod 600 .env

# Fill only empty passwords: a set one is never changed (the database was initialised with it).
new_login=""
if [ -z "$(env_get APP_PASSWORD)" ]; then
    new_login="$(secret)"
    env_set APP_PASSWORD "$new_login"
fi
if [ -z "$(env_get POSTGRES_PASSWORD)" ]; then
    env_set POSTGRES_PASSWORD "$(secret)"
fi

port="${APP_PORT:-$(env_get APP_PORT)}"
port="${port:-8080}"

echo "deploy: building and starting the stack (the first build takes several minutes)"
docker compose up -d --build

echo -n "deploy: waiting for the app on port $port"
for _ in $(seq 1 60); do
    if curl -fsS -o /dev/null "http://localhost:$port/" 2>/dev/null; then
        echo
        ip="$(hostname -I 2>/dev/null | awk '{print $1}' || true)"
        echo "deploy: running at http://localhost:$port"
        [ -n "$ip" ] && echo "deploy: on your network: http://$ip:$port"
        if [ -n "$new_login" ]; then
            echo "deploy: login password (also saved in .env): $new_login"
        fi
        exit 0
    fi
    echo -n "."
    sleep 2
done
echo
docker compose logs --tail 40 app >&2 || true
die "the app did not answer on http://localhost:$port within 2 minutes (logs above)"
