# ChessServer
A small server for chess training

Self-hosted chess training: import your chess.com games, analyse them with Stockfish, find your
recurring mistakes, and drill your opening repertoires. C++ (Drogon) backend, React frontend,
Postgres, all run by Docker Compose.

## Setup

```sh
scripts/deploy.sh
```

That one command needs Docker with the compose plugin, plus curl. On the first run it creates `.env`
(mode 600) with generated `APP_PASSWORD` and `POSTGRES_PASSWORD` and prints the login password
once. Then it builds and starts the stack, waits until the app answers, and prints its URLs. Run
it again after pulling changes to rebuild: existing `.env` values and the database are kept, and
only empty passwords are ever filled in.

Manual alternative:

```sh
cp .env.example .env
# edit .env: set APP_PASSWORD (the login password) and POSTGRES_PASSWORD
# use strong, unique values for both, e.g. generate each with: openssl rand -base64 24
chmod 600 .env   # it holds both passwords
docker compose up -d --build
```

Open <http://localhost:8080> and log in with `APP_PASSWORD`. To use a different host port, set
`APP_PORT` in the environment or in `.env` (for example `APP_PORT=9090`).

### Other devices on your network

The server listens on all interfaces, so from a phone or another computer open
`http://<host-ip>:8080` (find the IP with `ip addr` or `ifconfig`). Plain HTTP is fine on a
trusted LAN.

### Internet access (HTTPS)

Do not expose port 8080 directly: the login cookie and password would travel unencrypted. Put a
TLS-terminating reverse proxy in front. A minimal Caddy example (automatic Let's Encrypt
certificates):

```
chess.example.com {
    reverse_proxy 127.0.0.1:8080
}
```

If Caddy runs on the same host, bind the app to loopback so only the proxy can reach it. Add a
`docker-compose.override.yml`:

```yaml
services:
  app:
    ports: !override
      - "127.0.0.1:8080:8080"
```

(or block port 8080 in your firewall). The session cookie has no `Secure` flag, so without HTTPS it
is sent in clear text; that is why the TLS proxy matters.

The login rate limit (5 attempts per minute) is keyed on the peer address, so behind a proxy all
clients share one bucket.

Login sessions are kept in the server's memory, so restarting the app container logs everyone out.

## Configuration

Set in `.env`. The app container reads all of it; the database container only receives
`POSTGRES_USER`, `POSTGRES_PASSWORD` and `POSTGRES_DB`. `APP_PASSWORD` and `POSTGRES_PASSWORD` are both required (Postgres will not initialise with an empty password); make them strong and unique, e.g. `openssl rand -base64 24`.

| Variable | Default | Meaning |
| --- | --- | --- |
| `APP_PASSWORD` | none, required | Password for the web login |
| `POSTGRES_USER` | `chess` | Database user |
| `POSTGRES_PASSWORD` | none, required | Database password |
| `POSTGRES_DB` | `chesstrain` | Database name |
| `DB_HOST` | `db` | Database host (set by compose) |
| `DB_PORT` | `5432` | Database port |
| `PORT` | `8080` | Port the server listens on inside the container |
| `STOCKFISH_PATH` | `/usr/games/stockfish` | Stockfish binary |
| `PUBLIC_DIR` | `/app/public` | Built frontend files |
| `OPENINGS_DIR` | `/app/data/openings` | Opening book (lichess chess-openings) |
| `ANALYSIS_WORKERS` | `2` | Games analysed in parallel (at least 1) |
| `ENGINE_DEPTH` | `16` | Stockfish search depth (at least 1) |
| `ENGINE_THREADS` | `1` | Stockfish threads per worker (at least 1) |
| `APP_PORT` | `8080` | Host port mapped to the app (compose only) |

## First analysis

After saving your chess.com username on the Setup page and importing, analysis runs in the background.
At the default depth of 16, expect roughly a few seconds to a minute per game, so a first import of
a few hundred games can take from tens of minutes to a few hours. Lower `ENGINE_DEPTH` or raise
`ANALYSIS_WORKERS` / `ENGINE_THREADS` to trade accuracy for speed. The timings depend on your CPU.

## Third-party code

`backend/third_party/chess.hpp` is Disservin's chess-library v0.9.12 (single header, commit
`e6ef6b7`, MIT licence), vendored into this repository.

## Tests

```sh
scripts/backend-test.sh        # builds the dev image, runs the C++ tests against a throwaway Postgres
(cd frontend && npm test)      # frontend unit tests
scripts/integration-test.sh    # builds and starts the full stack as project "chesstrain-it"
```

`integration-test.sh` uses its own temporary env file, project name and host port (`APP_PORT`,
default 18080), removes its containers and volume on exit, and leaves your `.env` and running stack
alone. It never contacts chess.com. It needs Docker Compose v2.24 or newer (`!override`),
and `APP_PORT` for the test must differ from the port your running stack uses.
