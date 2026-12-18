#!/usr/bin/env bash
# Build the dev image and run the backend unit tests against a throwaway Postgres.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE=chesstrain-build-env
# Names are unique per run so parallel invocations never collide. The build volume is per-run
# too (a shared ninja build dir is not safe for concurrent builds); set BUILD_VOL to reuse a
# named volume for faster serial runs. Optional: CTEST_REGEX filters tests (ctest -R).
RUN="$$-$RANDOM"
NET="chesstrain-test-net-$RUN"
PG="chesstrain-test-pg-$RUN"
OWN_VOL=0
if [ -z "${BUILD_VOL:-}" ]; then
    BUILD_VOL="chesstrain-build-$RUN"
    OWN_VOL=1
fi

cleanup() {
    docker rm -f "$PG" >/dev/null 2>&1 || true
    docker network rm "$NET" >/dev/null 2>&1 || true
    if [ "$OWN_VOL" = 1 ]; then docker volume rm "$BUILD_VOL" >/dev/null 2>&1 || true; fi
}
trap cleanup EXIT
cleanup

docker build --target build-env -t "$IMAGE" "$ROOT"

docker network create "$NET" >/dev/null
docker run -d --name "$PG" --network "$NET" \
    -e POSTGRES_USER=test -e POSTGRES_PASSWORD=test -e POSTGRES_DB=chesstrain_test \
    postgres:16 >/dev/null

# pg_isready can succeed during the postgres image's init phase (unix socket
# only, before the final restart), so wait for a real query over TCP instead.
ready=0
for _ in $(seq 1 60); do
    if docker exec -e PGPASSWORD=test "$PG" psql -h 127.0.0.1 -U test -d chesstrain_test -tAc 'select 1' >/dev/null 2>&1; then
        ready=1
        break
    fi
    sleep 1
done
[ "$ready" = 1 ] || { echo "Postgres did not become ready" >&2; exit 1; }

# Build dir lives in a named volume so incremental builds are fast and the
# host tree stays clean.
docker run --rm --network "$NET" \
    -v "$ROOT":/src -v "$BUILD_VOL":/build -w /src \
    -e CTEST_REGEX="${CTEST_REGEX:-}" \
    -e TEST_DATABASE_URL="host=$PG port=5432 dbname=chesstrain_test user=test password=test" \
    "$IMAGE" bash -c '
        set -e
        cmake -S backend -B /build -G Ninja -DCMAKE_BUILD_TYPE=Debug
        cmake --build /build -j"$(nproc)"
        ctest --test-dir /build --output-on-failure ${CTEST_REGEX:+-R "$CTEST_REGEX"}
    '
