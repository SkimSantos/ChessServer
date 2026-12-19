# Drill & puzzle side panel, live eval, retry — design

## Intent
While drilling a repertoire line or solving a puzzle, the user wants context next to the board:
the moves that led to the position and a live engine evaluation ("who is winning, by how much").
After a wrong move they want to try again instead of only seeing the answer.

## Goals
- **Drill panel:** the line's moves played so far, numbered ("1. e4 c6 2. d4"), and a live eval of
  the current position.
- **Puzzle panel:** the original game's moves up to the puzzle position, then the solution moves
  played so far, plus a live eval of the current position.
- **Eval display:** White's point of view, e.g. "+1.2 · White is better", "−3.4 · Black is winning",
  "0.0 · Equal", "M3 · White mates", with a thin white/black bar. Updates as depth increases.
- **Retry:** drill (after a wrong answer) and puzzles (after a wrong move) get a Retry button that
  restores the position for another try.

## Non-goals
- Server-side evaluation, best-move arrows from the live engine, or multi-PV.

## Approaches
1. Server `/api/eval` with a dedicated UciEngine. Not chosen.
2. **Stockfish in the browser (chosen by the user).** Engine work runs on the user's device and adds
   no server load.
3. Stored evals only. Rejected: it can't follow the position in the drill or the puzzle.

## Decisions
- **Engine:** Stockfish.js 19 "lite single-threaded" (`stockfish-19-lite-single.js` + `.wasm`,
  ≈1.9 MB). It needs no cross-origin isolation headers. The two files plus `Copying.txt` (GPLv3) are
  vendored into `frontend/public/stockfish/`, the same way `backend/third_party/chess.hpp` is.
  *My call:* the npm package is 205 MB unpacked (it ships every build), and only these files are
  needed.
- **Backend:** Drogon's static file allow-list gets `wasm` so the file is served (`application/wasm`).
- **`lib/engine.js`:** a single Web Worker, created lazily. `analyse(fen, onUpdate)` sends
  `stop` / `position fen` / `go depth 16`, and reports `{depth, cp, mate}` from White's point of
  view on each `info … score` line. A newer call supersedes the older one: stale updates are
  ignored. A pure `parseInfo(line, sideToMove)` handles the parsing and the POV flip.
- **`lib/evalLabel.js`:** a pure formatter (label text plus the bar fill percentage). Thresholds
  (*my call*): |cp| < 50 Equal, < 150 "slightly better", < 400 "better", otherwise "winning".
- **`components/EvalPanel.jsx`:** `useEval(fen)` hook plus the label, the bar and a muted
  "depth N". It shows "Engine unavailable" if the worker fails to load.
- **Move list:** a shared `components/MoveList.jsx` renders numbered SAN from a starting ply number.
  The puzzle game moves come from `GET /api/games/{gameId}` (moves before `ply`). Solution SANs
  are computed with chess.js.
- **Retry semantics:** the first answer is what counts. Drill: the wrong answer is already posted to
  the spaced-repetition schedule; a correct retry is not posted again, and play continues. Puzzle:
  the attempt is already recorded as failed; a solved retry shows "Solved on retry" and records
  nothing more. Retry is not offered after "Show solution".

## Tests
`parseInfo` (cp/mate, POV flip, lines without a score), `evalLabel` thresholds, drill retry state
(no second post), puzzle retry state, move numbering from a black-to-move start.

## Left to the builder
Styling details and the exact component split.
