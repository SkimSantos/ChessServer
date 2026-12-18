# chessTrain Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A self-hosted chess training site that imports the last 12 months of a chess.com user's games, engine-analyses them, shows what to train (losing openings, blunder timing after the opening, missed/allowed tactics), and trains multiple opening repertoires and tactic puzzles on a drag-and-drop board.

**Architecture:** One `app` container runs a Drogon (C++20) server that exposes a JSON API under `/api`, serves the built React SPA, and runs background import and Stockfish analysis workers. A second `db` container runs PostgreSQL 16. Chess rules in C++ come from Disservin's header-only `chess-library`; Stockfish is driven over UCI as a child process.

**Tech Stack:** C++20, CMake, Drogon, chess-library (`chess.hpp`), Stockfish, GoogleTest, PostgreSQL 16, React + Vite (JavaScript, JSX, plain CSS), react-router-dom, react-chessboard, chess.js, Vitest, Docker Compose.

**Spec:** `docs/superpowers/specs/2026-12-17-chess-train-design.md`

## Global Constraints

- Exactly two containers: `app` and `db`. `db` port is not published; `app` listens on `0.0.0.0:8080`.
- `APP_PASSWORD` env is required; the app exits with a clear error if it is empty.
- Secrets live in `.env` (git-ignored); `.env.example` is committed.
- Only `rules == "chess"` games; only archives for the current month + 11 previous; only games with `end_time` within the last 365 days.
- All insights use only games with `end_time` in the last 365 days and `username` = current setting.
- Analysis order: `end_time` DESC. Env defaults: `ANALYSIS_WORKERS=2`, `ENGINE_DEPTH=16`, `ENGINE_THREADS=1`, Hash 64 MB.
- win% = `50 + 50 * (2 / (1 + exp(-0.00368208 * cp)) - 1)`; mate → ±10000 cp. Grades by win% drop: Inaccuracy ≥ 10, Mistake ≥ 20, Blunder ≥ 30.
- Piece values P1 N3 B3 R5 Q9. Motif order: mate, fork, pin, skewer, discovered, hanging, other.
- Leitner intervals (days) for boxes 1–5: `0, 1, 3, 7, 21`.
- Login rate limit: 5 attempts / minute / IP. Session cookie: HttpOnly, SameSite=Lax, 30 days.
- chess.com requests are sequential, User-Agent `chessTrain/1.0`.
- Usernames are compared lower-cased everywhere.
- Frontend: plain CSS only, no CSS framework.
- UCI move strings are standard (castling `e1g1`, promotion `e7e8q`) on both sides.
- Commits: every "Commit" step means stage the files and have the user run `/helm:commit`. Never push.

## Review Focus

1. **Username typed in a different case than chess.com stores it** (`MagnusCarlsen` vs `magnuscarlsen`) → colour detection and dedup still work. Test: Task 6 `ParseMonth.CaseInsensitiveUser`.
2. **Game that ends in checkmate, stalemate, or has 0–1 moves (abandoned)** → no crash; the mating move is not graded a blunder; a game with 0 moves is marked analysed with no moves. Tests: Task 10 `AnalyseGame.MatingMoveIsOk`, `AnalyseGame.EmptyGame`.
3. **Stockfish crashes or hangs mid-game** → game is retried (max 3 attempts) then marked `failed`; the worker keeps running and other games proceed. Test: Task 10 `AnalyseGame.EngineFailureRetries`.
4. **Unknown chess.com username (404) or rate-limit (429)** → import status shows `error: user not found`; 429 retries with backoff; server stays up. Tests: Task 6 `ImportRun.UnknownUser`, `ImportRun.RetriesOn429`.
5. **Promotion and castling moves on the board** → drill/puzzle correctness compares `e7e8q` and `e1g1` correctly. Test: Task 15 `toUci` tests and Task 12 `MatchDepth.CastlingAndPromotion`.

---

## File Structure

```
.gitignore  .env.example  docker-compose.yml  Dockerfile  README.md
scripts/backend-test.sh           # build dev image, run ctest against throwaway Postgres
scripts/integration-test.sh       # compose up with test env, curl the API
backend/
  CMakeLists.txt
  third_party/chess.hpp           # vendored chess-library (pinned release)
  sql/001_init.sql
  data/openings/{a,b,c,d,e}.tsv   # Lichess chess-openings, fetched in Docker build (pinned commit)
  src/main.cpp                    # config, migrations, static/SPA, workers, controllers
  src/Config.{hpp,cpp}            # env → struct
  src/db/Migrations.{hpp,cpp}
  src/auth/{RateLimiter.hpp,RateLimiter.cpp,AuthFilter.hpp,AuthFilter.cpp,AuthController.cpp}
  src/settings/SettingsController.cpp
  src/chess/Pgn.{hpp,cpp}         # parse + replay PGN
  src/chess/Material.{hpp,cpp}    # material balance helpers
  src/openings/OpeningBook.{hpp,cpp}
  src/import/ChessCom.{hpp,cpp}   # pure parsing of chess.com JSON
  src/import/HttpFetcher.{hpp,cpp}# interface + Drogon impl
  src/import/ImportService.{hpp,cpp}
  src/import/ImportController.cpp
  src/engine/Engine.hpp           # interface
  src/engine/UciEngine.{hpp,cpp}  # Stockfish process
  src/analysis/Grading.{hpp,cpp}
  src/analysis/Tactics.{hpp,cpp}
  src/analysis/AnalyseGame.{hpp,cpp}  # pure: game + engine → per-move analysis
  src/analysis/AnalysisWorker.{hpp,cpp}  # queue, DB persistence, retries
  src/games/GamesController.cpp
  src/insights/InsightsRepo.{hpp,cpp}
  src/insights/InsightsController.cpp
  src/repertoire/Repertoire.{hpp,cpp}   # pure: matching, selection, deviation, Leitner, pickLine
  src/repertoire/RepertoireRepo.{hpp,cpp}
  src/repertoire/RepertoireController.cpp
  src/puzzles/PuzzlesController.cpp
  tests/*.cpp                      # one file per unit, named <Unit>Test.cpp
  tests/fixtures/{openings.tsv, month.json, games/*.pgn}
frontend/
  package.json  vite.config.js  index.html
  src/main.jsx  src/App.jsx  src/api.js
  src/lib/{uci.js, drillSession.js, puzzleSession.js}   (+ *.test.js)
  src/components/{Board.jsx, NavBar.jsx, EvalGraph.jsx, Histogram.jsx}
  src/pages/{Login,Setup,Dashboard,Games,GameView,Puzzles,Repertoires,RepertoireEditor,Drill,RepertoireCheck}.jsx
  src/styles/{base.css, board.css, dashboard.css, repertoire.css}
```

---

### Task 1: Project skeleton, build environment, containers, health endpoint

**Files:**
- Create: `.gitignore`, `.env.example`, `docker-compose.yml`, `Dockerfile`, `backend/CMakeLists.txt`, `backend/third_party/chess.hpp`, `backend/src/main.cpp`, `backend/src/Config.{hpp,cpp}`, `backend/tests/ConfigTest.cpp`, `scripts/backend-test.sh`

**Interfaces:**
- Produces: `struct Config { std::string appPassword, dbHost, dbName, dbUser, dbPassword, stockfishPath, publicDir, openingsDir; int dbPort, port, analysisWorkers, engineDepth, engineThreads; };` `Config loadConfig(const std::function<const char*(const char*)>& getenv);` (throws `std::runtime_error("APP_PASSWORD must be set")` when empty). Defaults: port 8080, workers 2, depth 16, threads 1, `stockfishPath=/usr/games/stockfish`, `publicDir=/app/public`, `openingsDir=/app/data/openings`.
- Produces: CMake targets `chesstrain_core` (static lib, all `src/` except `main.cpp`), `chesstrain` (exe), `chesstrain_tests` (GoogleTest, registered with ctest).
- Produces: `GET /api/health` → `{"ok":true}` (no auth).
- Produces: `Dockerfile` stages `build-env` (Ubuntu 24.04 + compilers, CMake, libgtest-dev, jsoncpp, uuid, zlib, openssl, libpq, Drogon built from a pinned release tag, `stockfish` apt package), `frontend-build` (node:22), `backend-build`, `runtime` (Ubuntu 24.04 slim + runtime libs + stockfish + binary + `/app/public` + `/app/data/openings`).

- [ ] **Step 1:** `git init`; write `.gitignore` (`.env`, `build/`, `node_modules/`, `frontend/dist/`), `.env.example` (`APP_PASSWORD=`, `POSTGRES_USER=chess`, `POSTGRES_PASSWORD=`, `POSTGRES_DB=chesstrain`).
- [ ] **Step 2: Write failing tests** `backend/tests/ConfigTest.cpp`:
  - `Config.MissingPasswordThrows`: env without `APP_PASSWORD` → `EXPECT_THROW(..., std::runtime_error)`.
  - `Config.Defaults`: only `APP_PASSWORD=x` → `port==8080`, `analysisWorkers==2`, `engineDepth==16`, `engineThreads==1`.
  - `Config.Overrides`: `ENGINE_DEPTH=20` → `engineDepth==20`.
- [ ] **Step 3:** Write `scripts/backend-test.sh`: build `--target build-env` image, start a throwaway `postgres:16` container on a private network, run `cmake -S backend -B build && cmake --build build -j && ctest --test-dir build --output-on-failure` inside build-env with the repo mounted, `TEST_DATABASE_URL` set, and a named volume for `build/`; remove the Postgres container on exit.
- [ ] **Step 4:** Run `scripts/backend-test.sh` → FAIL (Config not defined).
- [ ] **Step 5:** Implement `Config`, `CMakeLists.txt`, `main.cpp` (loads config, registers `/api/health`, listens on `0.0.0.0:port`). Vendor `chess.hpp` from a pinned chess-library release.
- [ ] **Step 6:** Run `scripts/backend-test.sh` → PASS.
- [ ] **Step 7:** Write `docker-compose.yml`: `db` (postgres:16, named volume `pgdata`, healthcheck `pg_isready`, no ports), `app` (build `.`, `env_file: .env`, `ports: "8080:8080"`, `depends_on: db: condition: service_healthy`). For now the frontend stage copies a placeholder `index.html`.
- [ ] **Step 8:** Run `cp .env.example .env` (fill test values), `docker compose up -d --build && curl -s localhost:8080/api/health` → `{"ok":true}`.
- [ ] **Step 9:** Commit.

### Task 2: Database schema and migrations

**Files:**
- Create: `backend/sql/001_init.sql`, `backend/src/db/Migrations.{hpp,cpp}`, `backend/tests/MigrationsTest.cpp`
- Modify: `backend/src/main.cpp` (create `DbClient`, run migrations before listening)

**Interfaces:**
- Produces: `void runMigrations(const drogon::orm::DbClientPtr& db, const std::string& sqlDir);` Applies `NNN_*.sql` in order inside a transaction each, recording names in `schema_migrations(name text primary key, applied_at timestamptz)`. Idempotent.
- Produces schema (spec §6 plus these decided additions):
  - `games`: add `username text not null`, `attempts int not null default 0`, `repertoire_id int null`, `rep_exit_ply int null`; `status` in `('pending','in_progress','analyzed','failed')`; index on `(username, end_time desc)`, `(status, end_time desc)`.
  - `import_months(username, month_url, imported_at, primary key(username, month_url))`.
  - `moves`: evals stored from the **mover's** point of view.
  - `rep_nodes`: add `fen_after text not null`; index `(repertoire_id, epd_before)`; `on delete cascade` from parent and repertoire.
  - `drill_state.node_id` and `puzzle_attempts` cascade on delete.
- Test helper: `backend/tests/TestDb.hpp` → `drogon::orm::DbClientPtr testDb();` connects to `TEST_DATABASE_URL`, drops and recreates schema `public`; tests calling it `GTEST_SKIP()` when the env var is unset.

- [ ] **Step 1: Write failing tests** `MigrationsTest.cpp`:
  - `Migrations.CreatesTables`: after `runMigrations`, `select count(*) from information_schema.tables where table_name in ('games','moves','repertoires','rep_nodes','drill_state','puzzle_attempts','settings','import_months')` == 8.
  - `Migrations.Idempotent`: running twice does not throw; `schema_migrations` has 1 row.
- [ ] **Step 2:** Run `scripts/backend-test.sh` → FAIL.
- [ ] **Step 3:** Write `001_init.sql` and implement `runMigrations`; call it from `main.cpp` with `/app/sql`. Copy `backend/sql` into the runtime image.
- [ ] **Step 4:** Run `scripts/backend-test.sh` → PASS.
- [ ] **Step 5:** Commit.

### Task 3: Shared password login, auth filter, settings

**Files:**
- Create: `backend/src/auth/RateLimiter.{hpp,cpp}`, `backend/src/auth/AuthFilter.{hpp,cpp}`, `backend/src/auth/AuthController.cpp`, `backend/src/settings/SettingsController.cpp`, `backend/tests/RateLimiterTest.cpp`, `backend/tests/AuthTest.cpp`
- Modify: `backend/src/main.cpp` (enable sessions, 30-day timeout, cookie flags)

**Interfaces:**
- Produces: `class RateLimiter { public: RateLimiter(int maxAttempts, std::chrono::seconds window); bool allow(const std::string& key, std::chrono::steady_clock::time_point now); };` (thread-safe).
- Produces: `bool passwordMatches(std::string_view given, std::string_view expected);` (constant-time compare).
- Produces: `AuthFilter` (Drogon `HttpFilter`, name `"AuthFilter"`): 401 `{"error":"unauthorized"}` unless session key `"auth"` is `true`. Applied to every `/api/*` route except `/api/health`, `/api/login`.
- Produces endpoints: `POST /api/login {password}` → 200 `{"ok":true}` / 401 / 429 `{"error":"too many attempts"}`; `POST /api/logout`; `GET /api/session` → `{"authenticated":bool}` (no filter); `GET /api/settings` → `{"username": string|null}`; `PUT /api/settings {username}` → stores lower-cased, trimmed; 400 if empty or not matching `^[a-z0-9_-]{3,25}$`.
- Settings access for other tasks: `std::optional<std::string> currentUsername(const drogon::orm::DbClientPtr&);` in `backend/src/settings/Settings.hpp`.

- [ ] **Step 1: Write failing tests**
  - `RateLimiter.AllowsFiveThenBlocks`: 5 × `allow("ip", t)` true, 6th false.
  - `RateLimiter.ResetsAfterWindow`: 6th at `t + 61s` true.
  - `RateLimiter.PerKey`: blocking `"a"` does not block `"b"`.
  - `Auth.PasswordMatches`: `("abc","abc")` true, `("abd","abc")` false, `("ab","abc")` false.
  - `Settings.NormalisesUsername` (DB): store `"  MagnusCarlsen "` → `currentUsername()=="magnuscarlsen"`.
- [ ] **Step 2:** Run `scripts/backend-test.sh` → FAIL.
- [ ] **Step 3:** Implement the units, controllers and filter.
- [ ] **Step 4:** Run `scripts/backend-test.sh` → PASS.
- [ ] **Step 5:** Commit.

### Task 4: PGN parsing and replay

**Files:**
- Create: `backend/src/chess/Pgn.{hpp,cpp}`, `backend/tests/PgnTest.cpp`, `backend/tests/fixtures/games/{caro_advance.pgn, mate.pgn, castle_promo.pgn, empty.pgn}`

**Interfaces:**
- Produces:
  ```cpp
  struct Ply { std::string san, uci, fenBefore, epdBefore, epdAfter; std::optional<int> clockMs; };
  struct ParsedGame { std::map<std::string,std::string> headers; std::vector<Ply> plies; std::string finalFen; };
  ParsedGame parseAndReplay(const std::string& pgn);   // throws std::invalid_argument on illegal move
  std::string epdOf(const std::string& fen);           // first 4 FEN fields
  ```
  Clock comes from `{[%clk h:mm:ss(.s)]}` comments. Variations and other comments are ignored.

- [ ] **Step 1: Write failing tests**
  - `Pgn.ParsesHeadersAndMoves`: `caro_advance.pgn` (1.e4 c6 2.d4 d5 3.e5 Bf5) → `headers["White"]` set, 6 plies, `plies[4].uci=="e4e5"`, `plies[0].epdBefore=="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -"`.
  - `Pgn.ReadsClock`: ply with `{[%clk 0:02:59.9]}` → `clockMs==179900`.
  - `Pgn.CastlingAndPromotionUci`: `castle_promo.pgn` → `O-O` by white gives `"e1g1"`; a promotion gives `"...8q"`.
  - `Pgn.EmptyGame`: headers only → 0 plies, `finalFen` = start position.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement with chess-library's PGN `StreamParser` + visitor and `uci::moveToUci` (chess960 off).
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 5: Opening book

**Files:**
- Create: `backend/src/openings/OpeningBook.{hpp,cpp}`, `backend/tests/OpeningBookTest.cpp`, `backend/tests/fixtures/openings.tsv`
- Modify: `Dockerfile` (fetch `a.tsv`…`e.tsv` from `lichess-org/chess-openings` at a pinned commit into `/app/data/openings`)

**Interfaces:**
- Consumes: `parseAndReplay`, `epdOf` (Task 4).
- Produces:
  ```cpp
  struct OpeningInfo { std::string family, variation; int bookExitPly; }; // 1-based; plies+1 if never left
  class OpeningBook {
   public:
    static OpeningBook loadTsvFiles(const std::vector<std::string>& paths); // header row "eco\tname\tpgn"
    bool contains(const std::string& epd) const;
    OpeningInfo identify(const std::vector<Ply>& plies) const;
  };
  ```
  Every position along every book line is "in book". Names attach to the final position of each line. `identify` uses the deepest named position the game reaches while still in book. The name is split at the first `": "` into family and variation. No name → family `"Unknown"`.

- [ ] **Step 1:** Write fixture `openings.tsv`: `B00 King's Pawn Game 1. e4`, `B10 Caro-Kann Defense 1. e4 c6`, `B12 Caro-Kann Defense: Advance Variation 1. e4 c6 2. d4 d5 3. e5`, `C00 French Defense 1. e4 e6`.
- [ ] **Step 2: Write failing tests**
  - `OpeningBook.AdvanceCaro`: 1.e4 c6 2.d4 d5 3.e5 Bf5 → family `"Caro-Kann Defense"`, variation `"Advance Variation"`, `bookExitPly==6`.
  - `OpeningBook.LeavesEarly`: 1.e4 c6 2.Nc3 → `"Caro-Kann Defense"`, `""`, `bookExitPly==3`.
  - `OpeningBook.Unknown`: 1.d4 → `"Unknown"`, `bookExitPly==1`.
  - `OpeningBook.NeverLeaves`: 1.e4 e6 → `"French Defense"`, `bookExitPly==3`.
- [ ] **Step 3:** Run → FAIL.
- [ ] **Step 4:** Implement.
- [ ] **Step 5:** Run → PASS.
- [ ] **Step 6:** Commit.

### Task 6: chess.com import

**Files:**
- Create: `backend/src/import/ChessCom.{hpp,cpp}`, `backend/src/import/HttpFetcher.{hpp,cpp}`, `backend/src/import/ImportService.{hpp,cpp}`, `backend/src/import/ImportController.cpp`, `backend/tests/ChessComTest.cpp`, `backend/tests/ImportServiceTest.cpp`, `backend/tests/fixtures/month.json`

**Interfaces:**
- Consumes: `currentUsername` (Task 3), `parseAndReplay` (Task 4), `OpeningBook::identify` (Task 5).
- Produces:
  ```cpp
  std::vector<std::string> archivesInWindow(const std::vector<std::string>& archiveUrls, std::chrono::sys_days today);
  struct ChessComGame { std::string url, pgn, timeClass; char userColor; char result; // 'W','D','L'
                        std::string white, black; int whiteElo, blackElo; std::chrono::sys_seconds endTime; };
  std::vector<ChessComGame> parseMonth(const Json::Value& month, const std::string& username, std::chrono::sys_seconds now);
  char resultFor(const std::string& chessComResultCode); // "win"→'W'; agreed,repetition,stalemate,insufficient,50move,timevsinsufficient→'D'; else 'L'
  struct FetchResult { int status; std::string body; };
  class HttpFetcher { public: virtual ~HttpFetcher() = default; virtual FetchResult get(const std::string& url) = 0; };
  class DrogonHttpFetcher : public HttpFetcher { ... };  // User-Agent chessTrain/1.0, TLS
  struct ImportStatus { std::string state; /* idle|running|error */ std::string message; int monthsDone, monthsTotal; };
  class ImportService {
   public:
    ImportService(drogon::orm::DbClientPtr, std::shared_ptr<HttpFetcher>, const OpeningBook&,
                  std::function<void()> onNewGames, std::function<void(std::chrono::seconds)> sleep);
    void run(const std::string& username, std::chrono::sys_seconds now); // synchronous
    ImportStatus status() const;
  };
  ```
  `archivesInWindow` keeps URLs whose trailing `/YYYY/MM` is within the current month and the 11 before it. `run` fetches sequentially and skips months already in `import_months`, except the current month. It inserts with `ON CONFLICT (chesscom_url) DO NOTHING`, setting `status='pending'`, opening family/variation and `book_exit_ply`, then records the month. On 429 it sleeps 2, 4, 8 s and retries up to 3 times. On 404 or 410 for the archives URL it sets state `error` with message `"user not found"`. Games whose PGN fails to replay are skipped and logged.
- Endpoints: `POST /api/import` → 202, or 409 if already running, or 400 if no username; runs `ImportService::run` on a background thread. `GET /api/import/status` → `{state, message, monthsDone, monthsTotal, games:{total, pending, analyzed, failed}}`, counts for the current username.

- [ ] **Step 1: Write failing tests**
  - `ArchivesInWindow.KeepsTwelveMonths`: today 2026-12-17, URLs `.../2025/12`, `.../2026/01`, `.../2026/12` → keeps `2026/01` and `2026/12` only.
  - `ParseMonth.FiltersRulesAndAge`: fixture with a chess960 game and a game 400 days old → both excluded.
  - `ParseMonth.CaseInsensitiveUser`: username `"magnuscarlsen"`, fixture white `"MagnusCarlsen"` → `userColor=='w'`.
  - `ResultFor.Codes`: `"win"`→`'W'`, `"repetition"`→`'D'`, `"timevsinsufficient"`→`'D'`, `"resigned"`→`'L'`, `"abandoned"`→`'L'`.
  - `ImportRun.DedupAndSkipMonths` (DB, fake fetcher): run twice → games count unchanged; second run fetches only the archives URL and the current month.
  - `ImportRun.UnknownUser` (DB): fetcher returns 404 for archives → `status().state=="error"`, `message=="user not found"`.
  - `ImportRun.RetriesOn429` (DB): month URL returns 429 once then 200 → games inserted; `sleep` called once with 2s.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement the units, the fetcher and the controller.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 7: Stockfish UCI engine

**Files:**
- Create: `backend/src/engine/Engine.hpp`, `backend/src/engine/UciEngine.{hpp,cpp}`, `backend/tests/UciEngineTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct EngineResult { std::optional<int> cp, mate; std::string bestUci; std::vector<std::string> pv; }; // side-to-move POV; pv ≤ 6 plies
  class Engine { public: virtual ~Engine() = default; virtual EngineResult analyse(const std::string& fen, int depth) = 0; };
  class UciEngine : public Engine {
   public:
    UciEngine(std::string path, int threads, int hashMb, std::chrono::seconds timeout = std::chrono::seconds(60));
    EngineResult analyse(const std::string& fen, int depth) override; // throws std::runtime_error on crash/timeout
  };
  ```
  The process is spawned with `posix_spawn` and pipes; it sends `uci`, `setoption`, `isready` and `ucinewgame`. The last `info depth` line before `bestmove` gives the score and PV. On a timeout or EOF it kills the process and throws; the next `analyse` call respawns it.

- [ ] **Step 1: Write failing tests**
  - `UciEngine.FindsMateInOne`: `"6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1"`, depth 10 → `mate==1`, `bestUci=="a1a8"`.
  - `UciEngine.StartPositionNearEqual`: start FEN, depth 10 → `cp` in `[-100, 100]`, `pv.size()` in `[1,6]`.
  - `UciEngine.BadPathThrows`: path `/nonexistent` → `EXPECT_THROW(analyse(...), std::runtime_error)`.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 8: Move grading

**Files:**
- Create: `backend/src/analysis/Grading.{hpp,cpp}`, `backend/tests/GradingTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  enum class Grade { Ok, Inaccuracy, Mistake, Blunder };
  std::string toString(Grade);                       // "ok","inaccuracy","mistake","blunder"
  int scoreToCp(std::optional<int> cp, std::optional<int> mate); // mate>0 → 10000, mate<=0 → -10000
  double winPercent(int cp);
  Grade gradeDrop(double winDrop);
  ```

- [ ] **Step 1: Write failing tests**
  - `Grading.WinPercent`: `winPercent(0)==50`; `winPercent(300)` ≈ `75.1126` (±0.001); `winPercent(-300)` ≈ `24.8874`; `winPercent(10000)` ≈ `100.0`.
  - `Grading.MateToCp`: `(nullopt, 3)` → 10000; `(nullopt, -2)` → -10000; `(42, nullopt)` → 42.
  - `Grading.Thresholds`: `9.99`→Ok, `10`→Inaccuracy, `19.99`→Inaccuracy, `20`→Mistake, `30`→Blunder.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 9: Tactic detection

**Files:**
- Create: `backend/src/chess/Material.{hpp,cpp}`, `backend/src/analysis/Tactics.{hpp,cpp}`, `backend/tests/TacticsTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  int pieceValue(chess::PieceType);                 // P1 N3 B3 R5 Q9 K0
  int materialGain(const std::string& fen, const std::vector<std::string>& pv); // for side to move
  struct TacticTag { std::string motif, sub; };     // motif: mate|fork|pin|skewer|discovered|hanging|other
  std::optional<TacticTag> detectTactic(const std::string& fen, const std::vector<std::string>& pv, std::optional<int> mate);
  ```
  `materialGain` plays the PV, truncated to at most 6 plies and to an even length when it has ≥ 2 plies. It returns (own − enemy) at the end minus (own − enemy) at the start, counting promotions. `detectTactic` returns `nullopt` when `mate` is not in `1..3` and `materialGain < 2`. Otherwise it returns the first match, in order:
  - **mate** if `mate` is in `1..3`. Sub `back_rank` when the final mating move is by a rook or queen along the mated king's back rank, the king is on that rank, and every square in front of it on the next rank is occupied by its own pawns.
  - **fork**: after `pv[0]`, the moved piece attacks ≥ 2 targets. A target is the enemy king, an enemy piece of higher value, or an undefended enemy piece. Sub `<piece>_fork`, e.g. `knight_fork`.
  - **pin**: the moved piece is a slider, and on one of its rays the first enemy piece X has behind it an enemy piece Y with value(Y) > value(X) or Y = king.
  - **skewer**: as pin, but X is the king or value(X) > value(Y).
  - **discovered**: `pv[0]`'s from-square was the only blocker between a friendly slider and an enemy target (king, value ≥ 3, or undefended).
  - **hanging**: `pv[0]` captures an undefended piece, or a piece of higher value than the capturer.
  - otherwise **other**.

- [ ] **Step 1: Write failing tests** (each: FEN, PV, mate → expected):
  - `Tactics.KnightFork`: `"r3k3/8/8/1N6/8/8/8/4K3 w - - 0 1"`, `{"b5c7","e8d7","c7a8","d7c8"}` → `fork`/`knight_fork`.
  - `Tactics.Pin`: `"4k3/8/8/4n3/8/8/8/R5K1 w - - 0 1"`, `{"a1e1","e8d8","e1e5","d8d7"}` → `pin`.
  - `Tactics.Skewer`: `"4q3/8/8/4k3/8/8/8/R5K1 w - - 0 1"`, `{"a1e1","e5d6","e1e8","d6d7"}` → `skewer`.
  - `Tactics.Discovered`: `"8/4q3/8/1k6/8/8/4N3/4RK2 w - - 0 1"`, `{"e2c3","b5c6","e1e7","c6d6"}` → `discovered`.
  - `Tactics.Hanging`: `"4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1"`, `{"d1d5","e8e7"}` → `hanging`.
  - `Tactics.BackRankMate`: `"6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1"`, `{"a1a8"}`, mate 1 → `mate`/`back_rank`.
  - `Tactics.OtherWhenNoMotif`: `"4k3/P7/8/8/8/8/8/4K3 w - - 0 1"`, `{"a7a8q","e8e7"}` → `other`.
  - `Tactics.NoneWithoutGain`: start FEN, `{"e2e4","e7e5"}` → `nullopt`.
  - `Material.GainCountsPromotion`: promotion FEN above → `materialGain==8`.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement with chess-library `attacks::` bitboards.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 10: Game analysis and background workers

**Files:**
- Create: `backend/src/analysis/AnalyseGame.{hpp,cpp}`, `backend/src/analysis/AnalysisWorker.{hpp,cpp}`, `backend/tests/AnalyseGameTest.cpp`, `backend/tests/AnalysisWorkerTest.cpp`, `backend/tests/FakeEngine.hpp`
- Modify: `backend/src/main.cpp` (start workers; call `wake()` from the import's `onNewGames`)

**Interfaces:**
- Consumes: `Engine` (Task 7), `Grading` (Task 8), `detectTactic` (Task 9), `parseAndReplay` (Task 4).
- Produces:
  ```cpp
  struct MoveAnalysis { int ply; /* 1-based */ std::string san, uci, fenBefore; int evalBefore, evalAfter; // cp, mover POV, mate mapped
                        std::optional<int> mateBefore, mateAfter; std::string bestUci; std::vector<std::string> pv;
                        double winDrop; Grade grade; std::optional<std::string> tacticKind; // "missed"|"allowed"
                        std::optional<TacticTag> tactic; std::optional<int> clockMs; };
  std::vector<MoveAnalysis> analyseGame(const ParsedGame&, Engine&, int depth, char userColor);
  class AnalysisWorker {
   public:
    AnalysisWorker(drogon::orm::DbClientPtr, std::function<std::unique_ptr<Engine>()> makeEngine, int depth, int count);
    void start(); void stop(); void wake();
    bool processOne(); // claim newest pending game (FOR UPDATE SKIP LOCKED), analyse, persist; false if none
  };
  ```
  `analyseGame` searches N+1 positions. `evalBefore[i]` = score of position i; `evalAfter[i]` = −score of position i+1. If the final position is checkmate, `evalAfter` of the last ply is `+10000`; if stalemate or another draw, `0`. No engine call is made on terminal positions. Only user plies get a non-`Ok` grade. For a user Mistake or Blunder:
  - `allowed` = `detectTactic(fen after the move, pv of ply i+1, mate of ply i+1)`.
  - `missed` = `detectTactic(fenBefore, pv of ply i, mate of ply i)`, but only if `uci != bestUci`.
  - If both exist, store `allowed`.

  `processOne` sets `in_progress`, writes all `moves` rows and sets `status='analyzed', analyzed_at=now()` in one transaction. On exception it increments `attempts`, setting `status='failed'` if `attempts>=3`, else `'pending'`, and the engine is recreated. On startup, `in_progress` rows are reset to `pending`. After a successful game, it calls `RepertoireRepo::assignGame(gameId)` (Task 13; until then a no-op hook `std::function<void(int64_t)> onAnalyzed`).
- `FakeEngine`: returns scripted `EngineResult`s keyed by FEN; can be set to throw.

- [ ] **Step 1: Write failing tests** `AnalyseGameTest.cpp`:
  - `AnalyseGame.GradesUserMovesOnly`: scripted evals with drop 35 on a user ply and 35 on an opponent ply → user ply `Blunder`, opponent ply `Ok`.
  - `AnalyseGame.EvalSigns`: position i score +50 (side to move), position i+1 score +80 (opponent) → `evalBefore==50`, `evalAfter==-80`.
  - `AnalyseGame.AllowedPreferred`: blunder where both detectors would match → `tacticKind=="allowed"`.
  - `AnalyseGame.MatingMoveIsOk`: `mate.pgn` ending in checkmate by the user → last ply `Ok`, `evalAfter==10000`.
  - `AnalyseGame.EmptyGame`: 0 plies → empty vector, engine not called.
  - `AnalysisWorker.NewestFirst` (DB): two pending games → first `processOne` analyses the later `end_time`.
  - `AnalyseGame.EngineFailureRetries` (DB, worker): engine throws → after 1 call `status=='pending'`, `attempts==1`; after 3 → `'failed'`; another pending game still gets analysed.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 11: Games API and insights

**Files:**
- Create: `backend/src/games/GamesController.cpp`, `backend/src/insights/InsightsRepo.{hpp,cpp}`, `backend/src/insights/InsightsController.cpp`, `backend/tests/InsightsRepoTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct InsightFilter { std::string username; std::optional<char> color; std::optional<std::string> timeClass;
                         std::optional<std::chrono::sys_days> from, to; }; // always clamped to last 365 days
  struct OpeningRow { std::string family, variation; int games, wins, draws, losses; double scorePct; };
  struct TimingBucket { int movesAfterExit; /* 0..14, 15 = 15+ */ int firstMistakes, firstBlunders; };
  struct TacticRow { std::string kind, motif, sub; int count; double avgDrop; };
  struct SummaryItem { std::string type /* opening|missed|allowed */, label; int count; double metric; };
  class InsightsRepo {
   public:
    explicit InsightsRepo(drogon::orm::DbClientPtr);
    std::vector<OpeningRow> openings(const InsightFilter&, bool byVariation, int minGames = 5);   // sorted scorePct asc
    std::vector<TimingBucket> blunderTiming(const InsightFilter&, std::optional<std::string> family, bool relativeToRepertoire);
    std::vector<TacticRow> tactics(const InsightFilter&);                                          // sorted count desc
    std::vector<SummaryItem> summary(const InsightFilter&);   // ≤3: worst opening, top missed, top allowed (by count*avgDrop)
    struct Coverage { int analyzed, total; } coverage(const InsightFilter&);
  };
  ```
  Score % = (wins + 0.5·draws) / games · 100. Timing uses, per game, the first user ply graded mistake (and separately blunder) with `ply >= exit`, where exit is `book_exit_ply`, or `rep_exit_ply` when `relativeToRepertoire` (games without one are excluded). Bucket = `min((ply - exit) / 2, 15)`. Opening label in summary: `"<family> as <White|Black>"`.
- Endpoints (query params `color`, `timeClass`, `from`, `to`): `GET /api/games?limit&offset` → `{items:[{id, url, white, black, userColor, result, timeClass, endTime, family, variation, status}], total}`; `GET /api/games/{id}` → game + `moves[]` (all `MoveAnalysis` fields); `GET /api/insights/openings?group=family|variation`; `GET /api/insights/blunder-timing?family&relativeTo=book|repertoire`; `GET /api/insights/tactics`; `GET /api/insights/summary` → `{items, coverage:{analyzed,total}}`.

- [ ] **Step 1: Write failing tests** (DB, seeded rows inserted directly):
  - `Insights.OpeningScoreAndMinGames`: 5 Caro games (1W,1D,3L) + 4 French → Caro row only, `scorePct==30`.
  - `Insights.Window`: a game with `end_time` 400 days ago is excluded from all queries.
  - `Insights.TimingFirstOnly`: exit 7; user mistakes at plies 9 and 13 → bucket 1 count 1, bucket 3 count 0.
  - `Insights.TimingCap`: mistake at ply 60, exit 7 → bucket 15.
  - `Insights.TacticsGrouping`: 3 missed knight_fork, 1 allowed pin → rows `(missed,fork,knight_fork,3)` first.
  - `Insights.OtherUserIgnored`: games of username `"other"` do not count.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement repo and controllers.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 12: Repertoire logic (pure)

**Files:**
- Create: `backend/src/repertoire/Repertoire.{hpp,cpp}`, `backend/tests/RepertoireTest.cpp`

**Interfaces:**
- Consumes: `Ply` (Task 4).
- Produces:
  ```cpp
  struct RepNode { int64_t id; std::optional<int64_t> parentId; std::string epdBefore, san, uci, fenAfter; bool isUserMove, isMain; };
  struct Repertoire { int id; char color; std::vector<RepNode> nodes; };
  int matchDepth(const Repertoire&, const std::vector<Ply>&);   // consecutive plies from start found by (epdBefore, uci); user plies must be isMain
  enum class DeviationKind { UserDeviated, OpponentNewMove, EndOfRepertoire };
  struct Deviation { int ply; /* 1-based */ DeviationKind kind; std::string played; std::optional<std::string> expectedSan; };
  std::optional<Deviation> findDeviation(const Repertoire&, const std::vector<Ply>&); // nullopt if game never left
  std::optional<int> selectRepertoire(const std::vector<Repertoire>&, char userColor, const std::vector<Ply>&); // max depth > 0; tie → lowest id
  std::optional<std::string> conflictingMain(const std::vector<Repertoire>& sameColor, int selfId, const std::string& epd, const std::string& uci);
  struct DrillState { int box; std::chrono::sys_seconds dueAt; int attempts, failures; };
  DrillState initialDrillState(std::chrono::sys_seconds now);   // box 1, due now
  DrillState applyAnswer(DrillState, bool correct, std::chrono::sys_seconds now);
  std::vector<RepNode> pickLine(const Repertoire&, const std::map<int64_t, DrillState>&, std::chrono::sys_seconds now);
  ```
  At the deviation ply: if some node has `epdBefore` equal to that position, `kind` is `UserDeviated` when the user moved there and `OpponentNewMove` otherwise; `expectedSan` is the main user move at that EPD. If no node matches the EPD, `kind` is `EndOfRepertoire`. Lines run root to leaf, following only main moves at user plies and all moves at opponent plies. `pickLine` returns the line with the most due user nodes (a missing state counts as due); ties go to fewer total attempts, then the lowest leaf id.

- [ ] **Step 1: Write failing tests**
  - `MatchDepth.Basic`: black repertoire 1.e4 c6 2.d4 d5; game 1.e4 c6 2.d4 d5 3.e5 → 4.
  - `MatchDepth.Transposition`: White repertoire with lines 1.d4 d5 2.c4 e6 3.Nc3 Nf6 and 1.c4 e6 2.d4 d5; game 1.c4 e6 2.d4 d5 3.Nc3 Nf6 4.Bg5 → 6 (plies 5–6 are found by EPD in the other line).
  - `MatchDepth.CastlingAndPromotion`: node uci `"e1g1"` matches game ply uci `"e1g1"`.
  - `FindDeviation.UserDeviated`: game 1.e4 e5 vs repertoire main 1…c6 → ply 2, `UserDeviated`, `played=="e5"`, `expectedSan=="c6"`.
  - `FindDeviation.OpponentNewMove`: game 1.d4 vs black repertoire with only 1.e4 at root EPD → ply 1, `OpponentNewMove`.
  - `FindDeviation.EndOfRepertoire`: game continues past a leaf → `EndOfRepertoire`.
  - `SelectRepertoire.Deepest`: two black repertoires matching 2 and 4 plies → the 4-ply one; equal depth → lowest id; none → nullopt.
  - `ConflictingMain.Detects`: another black repertoire has main `c6` at the same EPD, adding `e5` → returns `"c6"`.
  - `Leitner.Correct`: box 1 → box 2, due `now+1d`; box 5 → box 5, due `now+21d`.
  - `Leitner.Wrong`: box 4 → box 1, due `now`, `failures+1`.
  - `PickLine.MostDue`: two lines, one with 2 due nodes, one with 0 → the first.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 13: Repertoire API, storage, game assignment

**Files:**
- Create: `backend/src/repertoire/RepertoireRepo.{hpp,cpp}`, `backend/src/repertoire/RepertoireController.cpp`, `backend/tests/RepertoireRepoTest.cpp`
- Modify: `backend/src/main.cpp` (wire `onAnalyzed` → `assignGame`)

**Interfaces:**
- Consumes: Task 12 functions, `parseAndReplay` (Task 4).
- Produces:
  ```cpp
  class RepertoireRepo {
   public:
    explicit RepertoireRepo(drogon::orm::DbClientPtr);
    std::vector<Repertoire> all(std::optional<char> color = std::nullopt);
    struct AddResult { RepNode node; std::optional<std::string> warning; };
    AddResult addMove(int repertoireId, std::optional<int64_t> parentId, const std::string& uci); // throws std::invalid_argument if illegal
    void deleteNode(int repertoireId, int64_t nodeId);   // cascades subtree
    void setMain(int repertoireId, int64_t nodeId);      // unsets siblings
    void assignGame(int64_t gameId);                     // sets games.repertoire_id, rep_exit_ply (= deviation ply or null)
    void reassignAll();                                  // after any repertoire change, for current username
  };
  ```
  `addMove` computes `epdBefore` and `fenAfter` from the parent's `fen_after` (or the start position). `isUserMove` = side to move equals the repertoire colour. The first user move under a parent becomes main. If the move already exists, it returns the existing node. The warning text is `"Another <White|Black> repertoire plays <SAN> here"`.
- Endpoints: `GET/POST /api/repertoires` (`{name, color}`), `DELETE /api/repertoires/{id}`, `GET /api/repertoires/{id}/tree` → `{id, name, color, nodes:[RepNode + drill state]}`, `POST /api/repertoires/{id}/moves {parentId|null, uci}` → `{node, warning}`, `DELETE /api/repertoires/{id}/nodes/{nodeId}`, `POST /api/repertoires/{id}/nodes/{nodeId}/main`, `GET /api/repertoires/{id}/drill/next` → `{line:[RepNode]}` (empty if no lines), `POST /api/repertoires/{id}/drill/answer {nodeId, correct}`, `GET /api/repertoires/{id}/check` → `{games:[{gameId, url, endTime, ply, kind, played, expectedSan}], summary:{userDeviations, opponentNew, mostCommon:{ply, family, count}}}`. Every mutating endpoint calls `reassignAll()`.

- [ ] **Step 1: Write failing tests** (DB):
  - `RepertoireRepo.AddMoveBuildsTree`: add e2e4 (root), then c7c6 under it in a black repertoire → second node `isUserMove`, `isMain`, `epdBefore` after 1.e4.
  - `RepertoireRepo.IllegalMoveThrows`: `"e2e5"` → `std::invalid_argument`.
  - `RepertoireRepo.DeleteCascades`: deleting the root removes 2 nodes and their `drill_state`.
  - `RepertoireRepo.ConflictWarning`: two black repertoires, different main moves after 1.e4 → second add returns `warning == "Another Black repertoire plays c6 here"`.
  - `RepertoireRepo.AssignGame`: analysed game 1.e4 e5 for black user with repertoire 1.e4 c6 → `repertoire_id` set, `rep_exit_ply == 2`.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement repo and controller.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 14: Puzzles API

**Files:**
- Create: `backend/src/puzzles/PuzzlesController.cpp`, `backend/src/puzzles/PuzzleRepo.{hpp,cpp}`, `backend/tests/PuzzleRepoTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct Puzzle { int64_t gameId; int ply; std::string fen, motif, sub; std::vector<std::string> solution; /* pv from fenBefore */ };
  class PuzzleRepo {
   public:
    explicit PuzzleRepo(drogon::orm::DbClientPtr);
    std::optional<Puzzle> next(const std::string& username, std::optional<std::string> motif);
    void recordAttempt(int64_t gameId, int ply, bool solved);
  };
  ```
  A puzzle is a `moves` row with `tactic_kind='missed'`, within the 365-day window. `next` orders by number of solved attempts ascending, then `random()`. The solution is the stored PV truncated to end on the user's move, with at most 3 user moves (≤ 5 plies).
- Endpoints: `GET /api/puzzles?motif=` → `Puzzle` JSON, or 204 if none; `POST /api/puzzles/{gameId}/{ply}/attempt {solved}`.

- [ ] **Step 1: Write failing tests** (DB):
  - `Puzzles.OnlyMissed`: seed one missed and one allowed → `next` returns the missed one.
  - `Puzzles.SolvedLast`: two puzzles, one solved once → `next` returns the unsolved one.
  - `Puzzles.SolutionLength`: PV of 6 plies → solution has 5 plies.
  - `Puzzles.MotifFilter`: `motif="pin"` with only forks → `nullopt`.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit.

### Task 15: Frontend shell, login, setup, board, SPA serving

**Files:**
- Create: `frontend/package.json`, `frontend/vite.config.js` (dev proxy `/api` → `localhost:8080`), `frontend/index.html`, `frontend/src/{main.jsx, App.jsx, api.js}`, `frontend/src/lib/uci.js`, `frontend/src/lib/uci.test.js`, `frontend/src/api.test.js`, `frontend/src/components/{Board.jsx, NavBar.jsx}`, `frontend/src/pages/{Login.jsx, Setup.jsx}`, `frontend/src/styles/{base.css, board.css}`
- Modify: `Dockerfile` (`frontend-build` runs `npm ci && npm test && npm run build`; copy `dist/` to `/app/public`), `backend/src/main.cpp` (document root `publicDir`; non-`/api` GET that misses a file → `index.html`)

**Interfaces:**
- Produces `api.js`: `apiGet(path)`, `apiPost(path, body)`, `apiPut(path, body)`, `apiDelete(path)`. They return parsed JSON, or `null` on 204. On 401 they call the registered `onUnauthorized()` and throw `ApiError` (`{status, message}`). `setUnauthorizedHandler(fn)`.
- Produces `uci.js`: `toUci({from, to, promotion}) → string` (e.g. `"e7e8q"`); `fromUci(uci) → {from, to, promotion?}`.
- Produces `<Board fen orientation onMove arrows interactive />`. `onMove(uci, san) → boolean` (false = reject and snap back). It uses chess.js for legality and auto-promotes to a queen, and highlights legal target squares while dragging. `arrows`: `[{from, to, color}]`.
- Routes: `/login`, `/setup`, `/` (Dashboard), `/games`, `/games/:id`, `/puzzles`, `/repertoires`, `/repertoires/:id`, `/repertoires/:id/drill`, `/repertoires/:id/check`. Unauthenticated → `/login`. No username set → `/setup`.
- Setup page: username form (`PUT /api/settings`), Import button (`POST /api/import`), status polled every 3 s from `/api/import/status`, showing months progress and `analyzed / total` games, plus the error message when `state=="error"`.

- [ ] **Step 1: Write failing tests** (Vitest):
  - `toUci` → `{from:"e7",to:"e8",promotion:"q"}` → `"e7e8q"`; `{from:"e1",to:"g1"}` → `"e1g1"`; `fromUci("a7a8n")` → `{from:"a7",to:"a8",promotion:"n"}`.
  - `api 401`: mocked fetch returns 401 → handler called once, `ApiError.status===401`.
- [ ] **Step 2:** Run `cd frontend && npm test` → FAIL.
- [ ] **Step 3:** Implement the shell, pages, Board and SPA fallback.
- [ ] **Step 4:** Run `npm test` → PASS. Run `docker compose up -d --build`, open `http://localhost:8080/setup` → redirects to login; log in, set username, start import; status updates.
- [ ] **Step 5:** Commit.

### Task 16: Dashboard and game viewer

**Files:**
- Create: `frontend/src/pages/{Dashboard.jsx, Games.jsx, GameView.jsx}`, `frontend/src/components/{EvalGraph.jsx, Histogram.jsx}`, `frontend/src/styles/dashboard.css`

**Interfaces:**
- Consumes: the insights and games endpoints (Task 11), `<Board>` (Task 15).
- Dashboard:
  - Filter bar: colour, time class.
  - Coverage line: `"Based on {analyzed} of {total} games from the last 12 months"`.
  - "What to train" list (summary).
  - Openings table (toggle family/variation, worst first).
  - Blunder-timing histogram for the selected opening (book or repertoire toggle).
  - Tactics table: each row links to `/puzzles?motif=…`.
- Games: paged list with result, opening and status.
- GameView: board plus move list coloured by grade (inaccuracy / mistake / blunder CSS classes), with tactic labels beside mistakes. A click or the arrow keys step through moves, and an arrow shows the best move. `EvalGraph` is hand-rolled SVG, clamped to ±1000 cp, and clicking it jumps to that ply.

- [ ] **Step 1:** Implement the pages and components.
- [ ] **Step 2:** Run `npm test && npm run build` → PASS. Manually, with imported data: the dashboard shows tables; clicking a game opens the viewer and the arrow keys step through moves.
- [ ] **Step 3:** Commit.

### Task 17: Puzzles page

**Files:**
- Create: `frontend/src/lib/puzzleSession.js`, `frontend/src/lib/puzzleSession.test.js`, `frontend/src/pages/Puzzles.jsx`

**Interfaces:**
- Produces `puzzleSession.js`: `start(puzzle) → state`, `userMove(state, uci) → state`, where `state = {fen, index, status: "playing"|"solved"|"failed", autoReply?: uci}`. A correct move advances; if a reply follows, `autoReply` is set and `applyAutoReply(state)` advances again. A wrong move sets `failed`.
- Page: motif filter (from the URL query), Board, "Show solution" (arrows), "Next". On `solved`/`failed` it POSTs the attempt.

- [ ] **Step 1: Write failing tests**:
  - `puzzleSession solves 2-move puzzle`: solution `["b5c7","e8d7","c7a8"]`; moves `b5c7` → `autoReply=="e8d7"`; after `applyAutoReply`, `c7a8` → `solved`.
  - `wrong move fails`: first move `b5d6` → `failed`.
  - `promotion compares full uci`: solution `["a7a8q"]`, move `"a7a8n"` → `failed`.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run `npm test` → PASS.
- [ ] **Step 5:** Commit.

### Task 18: Repertoire editor, drill, check pages

**Files:**
- Create: `frontend/src/lib/drillSession.js`, `frontend/src/lib/drillSession.test.js`, `frontend/src/pages/{Repertoires.jsx, RepertoireEditor.jsx, Drill.jsx, RepertoireCheck.jsx}`, `frontend/src/styles/repertoire.css`

**Interfaces:**
- Consumes: repertoire endpoints (Task 13), `<Board>`.
- Produces `drillSession.js`: `start(line, color) → state` (auto-plays opponent nodes until the user's turn), `answer(state, uci) → {state, result: {nodeId, correct}}`. Wrong → `state.correction = {from, to}` and status `"showing"`; `continueAfterCorrection(state)` plays the right move and continues. End of line → `"done"`.
- Repertoires: list, create (name + colour), delete with confirmation.
- Editor: board and move tree (indented list, main moves bold). Playing a move calls `POST moves` and shows any `warning` as a banner. Clicking a tree node jumps there; there are buttons to delete a node and to set it as main.
- Drill: fetches `drill/next`, runs `drillSession`, POSTs each answer, shows "Next line" when done and "Nothing to drill" when the line is empty.
- Check: table of deviations (game link, move number, who deviated, played vs expected) with the summary sentence at the top.

- [ ] **Step 1: Write failing tests**:
  - `drill auto-plays opponent first`: Black line `[e2e4 (opponent), c7c6 (user)]` → after `start`, `fen` is the position after 1.e4 and status is `"awaiting"`.
  - `correct answer advances`: answer `"c7c6"` → `result.correct===true`, status `"done"`.
  - `wrong answer shows correction`: answer `"e7e5"` → `result.correct===false`, `correction` `{from:"c7",to:"c6"}`.
- [ ] **Step 2:** Run → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run `npm test` → PASS. Manually: create a Black repertoire, add 1.e4 c6 2.d4 d5, drill it, check against games.
- [ ] **Step 5:** Commit.

### Task 19: Integration test and README

**Files:**
- Create: `scripts/integration-test.sh`, `README.md`

**Interfaces:**
- `integration-test.sh` uses `docker compose -p chesstrain-it` with a temporary env file (`APP_PASSWORD=itpass`) and waits for `/api/health`. It asserts:
  1. `GET /api/games` → 401.
  2. 6 wrong logins → the 6th returns 429.
  3. A login with the correct password (after the 61 s window, or from a fresh project) → 200, and the cookie works for `GET /api/settings`.
  4. `PUT /api/settings {"username":"Bad Name!"}` → 400.
  5. `GET /repertoires` → 200 HTML containing `<div id="root">`.
  6. `POST /api/repertoires` then `POST moves` with `e2e4` → 200.

  It tears the stack down on exit and does not call chess.com.
- README covers:
  - setup (`cp .env.example .env`, set passwords, `docker compose up -d --build`);
  - opening it from other devices (`http://<host-ip>:8080`);
  - HTTPS reverse proxy for internet access (example Caddy snippet);
  - env vars and their defaults;
  - the expected first-analysis duration;
  - how to run both test scripts.

- [ ] **Step 1:** Write the script.
- [ ] **Step 2:** Run `scripts/integration-test.sh` → all assertions print `PASS`, exit 0.
- [ ] **Step 3:** Write the README.
- [ ] **Step 4:** Run `scripts/backend-test.sh && (cd frontend && npm test) && scripts/integration-test.sh` → all pass.
- [ ] **Step 5:** Commit.
