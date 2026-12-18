# chessTrain — Design

Date: 2026-12-17
Status: approved 2026-12-17

## 1. Intent

A personal chess-training site. It imports the user's games from chess.com, runs a
chess engine over them, and tells the user **what to train**:

1. Which openings they lose with most.
2. After which move (counted from leaving the opening) they blunder most.
3. Which tactics they miss most — forks first, then other motifs (pins, skewers, …).

It also lets them build **several opening repertoires** and train them on a
playable, drag-and-drop board, in two ways:

- **Drill**: the site plays the opponent's repertoire moves; the user answers by
  moving pieces; wrong answers are corrected and come back sooner.
- **Repertoire check**: for each real game, show where the game left the
  repertoire and what the repertoire says should have been played.

Missed tactics are also replayable on the board as "find the move" puzzles.

## 2. Goals, non-goals, anti-goals

**Goals**
- Import only the **last 12 months** of one chess.com user's games, incrementally (re-import
  fetches only new ones). Old habits the user has since dropped should not skew the insights.
- Engine-analyse every game in the background, **newest first**; results appear as they finish.
  The dashboard shows "based on N of M games analysed" while the backlog runs.
- Dashboard with the three insights above, filterable by colour and time class
  (bullet / blitz / rapid / daily).
- Multiple repertoires (each tied to a colour), built by playing moves on the board.
- Drill mode with simple spaced repetition; repertoire-vs-games check.
- Tactic puzzles from the user's own missed tactics.
- Runs with `docker compose up`: one app container, one database container.
- Usable from other devices (phone, laptop) on the network, protected by one shared password.

**Non-goals (v1)**
- Multiple users or accounts. One chess.com username, set in the UI (games are stored per
  username; switching keeps old data separate, dashboard shows the current username only).
- Chess variants (Chess960 etc.). Games whose `rules` is not `chess` are skipped.
- Playing full games against the engine.
- Time-trouble / clock analysis (clock data is stored, not analysed).
- Lichess import.

**Anti-goals** (would make it a failure even if it "works")
- Analysis that blocks the UI or the HTTP server while running.
- Tactic labels that are confidently wrong. When the detector is unsure it must
  say "other", not guess a motif.
- Losing analysis already done (re-imports or restarts must not redo finished games).

## 3. Constraints (decided by the user)

- **Backend**: C++ (C++20), **Drogon** web framework, **Disservin `chess-library`**
  (header-only) for move generation / positions, **Stockfish** as a separate process
  spoken to over UCI.
- **Frontend**: React, plain HTML (JSX) and plain CSS — no CSS framework.
  `react-chessboard` for the drag-and-drop board, `chess.js` for client-side move legality.
- **Deployment**: Docker. Exactly two containers via `docker-compose.yml`:
  - `app`: Drogon server + Stockfish binary + the built React files (served by Drogon as static files).
  - `db`: PostgreSQL 16 with a named volume.
- Code layout separated: `backend/` and `frontend/`.

## 4. Approaches considered

| | Approach | Trade-off |
|---|---|---|
| **A (chosen)** | Drogon + `chess-library` + Stockfish subprocess | Heavier first compile; least plumbing — built-in async Postgres client and thread pools for background analysis. |
| B | `cpp-httplib` + `libpqxx` + `chess-library` | Lighter, but we'd hand-write the analysis queue and threading. |
| C | Own move generator | Educational, weeks of work, bug-prone; tactic detection depends on it being exact. |

The user picked **A** because analysis is the core of the product, and A spends
effort there instead of on infrastructure.

## 5. Architecture

```
browser (React SPA)
   │  JSON over HTTP (/api/...)
   ▼
app container ── Drogon HTTP server
   │              ├─ ImportService      (chess.com API → games table)
   │              ├─ AnalysisWorker(s)  (queue → Stockfish UCI → moves table)
   │              │     ├─ MoveGrader
   │              │     └─ TacticDetector
   │              ├─ OpeningBook        (named-opening positions, loaded at startup)
   │              ├─ InsightsService    (SQL aggregations for dashboard)
   │              └─ RepertoireService  (trees, drill scheduling, game check)
   │              Stockfish processes (one per worker)
   ▼
db container ── PostgreSQL
```

### 5.1 Import (ImportService)
- chess.com public API, no auth:
  `GET https://api.chess.com/pub/player/{user}/games/archives` → list of monthly URLs,
  then `GET {monthUrl}` → games with `pgn`, `url`, `time_class`, `rules`, `white`, `black`, `end_time`.
- Requests are sequential (chess.com rate-limits parallel requests); generic User-Agent
  `chessTrain/1.0`. On HTTP 429, back off and retry.
- Only monthly archives from the last 12 months are fetched (current month + 11 before it), and
  only games with `end_time` within the last 365 days are stored.
- Months already imported are skipped, except the current month. Games are deduplicated
  by their chess.com `url` (unique key).
- Each new game is inserted with status `pending` and queued for analysis.
- Import runs as a background job; the UI polls `/api/import/status`.

### 5.2 Engine analysis (AnalysisWorker)
- N workers (env `ANALYSIS_WORKERS`, default 2), each owning one Stockfish process.
- Queue order: pending games by `end_time` descending (newest first). Newly imported games
  jump ahead of the old backlog. Expect the first full pass over thousands of games to take a day or more.
- Per game: for every position, run `go depth D` (env `ENGINE_DEPTH`, default 16),
  MultiPV 1, `Threads` = env `ENGINE_THREADS` (default 1), `Hash` 64 MB.
  Store the eval (cp or mate) and the best move + principal variation (first 6 plies).
- Analysis is idempotent per game: a game is marked `analyzed` only after all its moves are
  written in one transaction. On startup, `pending`/`in_progress` games are re-queued.
- Results are visible as soon as each game finishes.

### 5.3 Move grading (MoveGrader)
- Convert eval (from the mover's point of view) to win% with the Lichess formula:
  `win% = 50 + 50 * (2 / (1 + exp(-0.00368208 * cp)) - 1)`. Mate scores map to ±10000 cp.
- Drop = win% before − win% after the played move.
  - Inaccuracy ≥ 10, Mistake ≥ 20, Blunder ≥ 30 (win% points).
- Only the **user's** moves are graded for insights; opponent moves are still stored.

### 5.4 Tactic detection (TacticDetector)
Runs for every user move graded Mistake or Blunder. Two cases:

- **Missed**: the engine's best move (in the position before the user's move) starts a
  tactic the user didn't play.
- **Allowed**: after the user's move, the opponent's best reply starts a tactic.

The detector examines the first move of the relevant line (and, where noted, the
next 1–2 plies of the PV) using `chess-library` attack bitboards. Motifs, checked in this order,
first match wins:

| Motif | Rule |
|---|---|
| Mate | PV ends in mate within 5 plies. Sub-tag `back_rank` if the mated king is on its back rank and blocked by its own pawns. |
| Fork | After the move, the moved piece attacks ≥ 2 enemy targets, where a target is the king, or a piece of higher value, or an undefended piece; and the PV wins material within 3 plies. Sub-tag the forking piece (`knight_fork`, `pawn_fork`, …). |
| Pin | Move creates a line where a sliding piece attacks an enemy piece that cannot move without exposing a higher-value piece/king behind it, and the PV wins material. |
| Skewer | Like pin, but the front piece is the higher-value one (incl. king) and the PV wins the back piece. |
| Discovered attack | Moving piece uncovers a slider's attack on a valuable target (incl. discovered check), and the PV wins material. |
| Hanging piece | Best move simply captures an undefended (or under-defended) piece. |
| Other | Material or mate is won but none of the above match. |

Piece values: P1 N3 B3 R5 Q9. "Wins material" = material balance along the PV improves by ≥ 2
for the side to move. Accuracy goal: when a motif is labelled, it should be right; ambiguous
cases fall to `other` (see anti-goals).

### 5.5 Openings and "leaving the opening"
- **Opening name**: from the Lichess book (below), using the deepest book position the game
  reaches. Book names are "Family: Variation, Subvariation" → family = text before `:`,
  variation = rest. Dashboard groups by family, drill-down by variation. (chess.com's `ECOUrl`
  is not used: its slugs are inconsistent. Names may differ slightly from chess.com's.)
- **Leaving the opening (theory)**: the first ply whose resulting position is *not* in the
  opening book. The book is the Lichess `chess-openings` dataset (CC0, ~3,500 named lines),
  bundled into the image and loaded into memory at startup as a set of position keys (EPD).
- **"Blunder timing" insight**: for each user mistake/blunder, record
  `moves_after_book = (ply - book_exit_ply) / 2` (in full moves). Dashboard shows, per opening, a
  histogram of where the first mistake and first blunder occur after leaving book.
- If the user has a repertoire for that colour, the dashboard also shows the same measure
  relative to the **repertoire exit** (see 5.7).

### 5.6 Insights (InsightsService)
SQL aggregations, filters: colour, time class, date range. Insights only ever use games with
`end_time` in the last 365 days (a rolling window), so games that age out stop counting;
they stay in the DB and in the Games list.
1. **Openings**: games, W/D/L, score % per opening family (and per variation), sorted by worst
   score with a minimum sample (default 5 games).
2. **Blunder timing**: as in 5.5.
3. **Tactics**: counts of missed and allowed tactics by motif and sub-tag
   (e.g. "missed knight forks: 23"), each linking to the list of positions.
4. **Summary "what to train"**: top 3 items, ranked by frequency × average win% lost:
   the worst opening, the most frequent missed motif, and the most frequent allowed motif.

### 5.7 Repertoires (RepertoireService)
- A **repertoire** has a name and a colour. A user may have many (e.g. "White 1.e4",
  "Black vs 1.e4", "Black vs 1.d4").
- Stored as a plain **tree** per repertoire (one parent per node); each node also stores the EPD of
  the position before it. Transpositions are not merged in the tree, but are recognised when
  checking games and drilling, by matching positions on EPD.
  Each node: position, move (SAN + UCI), who moves, optional comment.
  At the user's turn exactly one move is "main" (others allowed as alternatives but not drilled);
  at the opponent's turn any number of replies.
- **Conflicts**: adding a user move where another repertoire of the same colour has a different
  main move at the same EPD is allowed, with a warning shown in the editor.
- **Building**: play moves on the board; each move is added to the selected repertoire.
  Moves can be deleted (removing the subtree). PGN import of a repertoire is a nice-to-have, not v1.
- **Drill**: picks a line (path from root to leaf), plays opponent moves automatically,
  waits for the user's move on the board. Correct → advance; wrong → show the right move
  (arrow), mark that node failed. Spaced repetition per user-move node: Leitner boxes 1–5,
  intervals 0, 1, 3, 7, 21 days; wrong answer resets to box 1. Lines with the most due nodes are
  picked first.
- **Repertoire selection (automatic)**: for a game, among repertoires of the user's colour, pick
  the one whose tree matches the game's moves for the most plies (by EPD); ties → lowest id.
  No match beyond ply 0 → game has no repertoire.
- **Repertoire check**: for every analysed game with a selected repertoire,
  find the first ply where the game left the tree. Report who left it (user = mistake in
  memory, opponent = new line to prepare), the move played and the repertoire move. Aggregated
  view: "you deviated from your own repertoire in 14 games, most often at Black's move 5 in
  the Caro-Kann".

### 5.8 Tactic puzzles
- Each missed tactic becomes a puzzle: the position before the user's move, side to move = user.
- User must play the engine's best move; for multi-move tactics, the site plays the opponent's
  PV replies and the user continues until the PV's material/mate gain is realised (max 3 user moves).
- Filter by motif. Puzzle success/failure is stored, so solved ones appear less.

## 6. Data model (PostgreSQL)

```
settings(key text pk, value text)                -- chesscom_username, etc.
import_months(username text, month_url text, imported_at timestamptz, pk(username, month_url))
games(id bigserial pk, username text, chesscom_url text unique, pgn text, user_color char(1),
      white text, black text, white_elo int, black_elo int, result char(1) -- W/D/L for user
      time_class text, end_time timestamptz, eco text, opening_family text,
      opening_variation text, book_exit_ply int, status text, analyzed_at timestamptz)
moves(game_id bigint fk, ply int, san text, uci text, fen_before text,
      eval_before int, eval_after int, mate_before int, mate_after int,
      best_uci text, pv text, win_drop real, grade text,  -- ok/inaccuracy/mistake/blunder
      tactic_kind text,  -- missed/allowed/null
      tactic_motif text, tactic_sub text, clock_ms int,
      primary key(game_id, ply))
repertoires(id serial pk, name text, color char(1))
rep_nodes(id bigserial pk, repertoire_id int fk, parent_id bigint fk null,
          epd_before text, san text, uci text, is_user_move bool, is_main bool, comment text)
drill_state(node_id bigint pk fk, box int, due_at timestamptz, attempts int, failures int)
puzzle_attempts(game_id, ply, attempted_at timestamptz, solved bool)
```
Schema migrations: plain numbered SQL files applied at app startup.

## 7. HTTP API (JSON)

**Auth**: one shared password from env `APP_PASSWORD` (app refuses to start without it).
`POST /api/login {password}` → Drogon session cookie (HttpOnly, SameSite=Lax, 30-day expiry);
`POST /api/logout`. Every other `/api/*` returns 401 without a valid session. Static files are
served without auth; the SPA shows a login screen on 401. Login attempts are rate-limited
(e.g. 5 / minute / IP). Server listens on `0.0.0.0:8080` so other LAN devices can reach it.
Plain HTTP is acceptable on a home LAN; for access from the internet, put it behind an HTTPS
reverse proxy (documented in README, not built).

```
GET/PUT  /api/settings                       username
POST     /api/import                          start import
GET      /api/import/status                   counts: fetched, pending, analysed
GET      /api/games?filters                   list
GET      /api/games/{id}                      game + per-move analysis
GET      /api/insights/openings?filters
GET      /api/insights/blunder-timing?filters
GET      /api/insights/tactics?filters
GET      /api/insights/summary?filters
GET      /api/puzzles?motif=..                next puzzle
POST     /api/puzzles/{gameId}/{ply}/attempt
GET/POST /api/repertoires                     list / create
DELETE   /api/repertoires/{id}
GET      /api/repertoires/{id}/tree
POST     /api/repertoires/{id}/moves          add move at a position
DELETE   /api/repertoires/{id}/nodes/{nodeId}
GET      /api/repertoires/{id}/drill/next     next line
POST     /api/repertoires/{id}/drill/answer   {nodeId, correct}
GET      /api/repertoires/{id}/check          game deviations
```
Everything else under `/` serves the React build (SPA fallback to `index.html`).

## 8. Frontend pages

- **Login**: password screen.
- **Setup / Import**: username field, import button, progress bar (import + analysis).
- **Dashboard**: "What to train" summary, openings table, blunder-timing histogram, tactics breakdown.
- **Games**: list with filters; game viewer with board, move list coloured by grade,
  eval graph, tactic labels on mistakes.
- **Puzzles**: board, motif filter, "show solution".
- **Repertoires**: list; editor (board + move tree); Drill; Check vs my games.

Shared `Board` component wraps `react-chessboard` + `chess.js`: drag-and-drop, legal-move
highlighting, orientation by colour, arrows for corrections.

```
┌─ chessTrain ──────────── Dashboard | Games | Puzzles | Repertoires | Setup ┐
│ What to train                                                             │
│  1. Caro-Kann as Black — 31% score over 42 games                          │
│  2. Missed knight forks — 23 times                                        │
│  3. Allowed pins — 17 times                                               │
│ ┌ Openings ──────────────┐  ┌ First blunder after book ─────────┐       │
│ │ Opening   G  W/D/L  %  │  │ ▂▅█▆▃▂▁  move 1 … 15+              │       │
│ └────────────────────────┘  └─────────────────────────────────────┘       │
└───────────────────────────────────────────────────────────────────────────┘
```

## 9. Build & run

- `backend/`: CMake, C++20. Dependencies via the Docker build (Drogon built from source or
  distro package, `chess-library` vendored header). Tests: GoogleTest.
- `frontend/`: Vite + React (JavaScript). `npm run build` → `dist/`.
- `app` Dockerfile, multi-stage: (1) node build of frontend, (2) C++ build of backend,
  (3) slim runtime with binary, Stockfish (distro package or official release binary),
  `dist/`, opening book file.
- `docker-compose.yml`: `app` (port 8080) depends on `db` (healthcheck); DB credentials and
  `APP_PASSWORD` via `.env` (`.env.example` committed, `.env` git-ignored). `db` port not published.

## 10. Testing (risky logic only)

- MoveGrader: win% formula, thresholds, mate handling.
- TacticDetector: one known position per motif (fork, pin, skewer, discovered, hanging, back-rank mate)
  plus negative cases that must fall to `other`.
- Opening book exit ply on known games.
- Repertoire: transposition merge, deviation detection (user vs opponent), Leitner scheduling.
- Import: dedup by URL, month skipping (with a fake HTTP client).
- Auth: 401 without session, login rate limit, wrong password.
- Repertoire auto-selection (deepest match, ties).

## 11. Left to the builder

- Exact Drogon project structure, controller layout, ORM vs raw SQL.
- How Stockfish is obtained in the image (package vs release binary).
- Chart rendering in the frontend (small chart lib or hand-rolled SVG).
- Exact SQL for aggregations and indexes.
- Visual styling, within plain CSS.

## 12. Calls made by Claude (for the user to check)

- Single user; shared password (user asked for other-device access).
- Two containers only: the C++ server also serves the React build.
- Engine depth 16 default, configurable; 2 workers.
- Lichess grading thresholds; Lichess CC0 opening book for "leaving theory" and for opening names.
- Repertoires are plain trees; transpositions matched by EPD, not merged.
- Conflicting main moves across repertoires: warn, allow.
- Games stored per username.
- Last 12 months only, analysed newest first (user's choice); rolling 365-day window for insights.
- Tactic motif rules and "fall to other when unsure".
- Leitner-box spaced repetition for drills.
- Repertoire PGN import deferred.
