# Mistakes drill

## Intent
Each repertoire gets a second drill that works through the positions where the user goes
wrong most often. It takes errors from their real games and from repertoire training, so
practice goes where it is needed. The normal drill only drills by due date.

## Goals
- One worklist per repertoire, built from three sources:
  1. **Left the repertoire (game):** in a game assigned to the repertoire, the user played
     a move other than the repertoire's main move. Answer: the repertoire move.
  2. **Opening mistake (game):** a user move in the first 20 plies of an assigned game,
     graded mistake or blunder. Answer: the engine's best move.
     - If the user had followed the repertoire move and that move was the mistake, the
       item is flagged "weak repertoire move" and the answer is still the engine move.
  3. **Drill failure:** a repertoire move with `drill_state.failures > 0`. Answer: that
     node's move.
- Items are keyed by (position EPD, answer move). Counts from every source are summed.
- Order: highest count first, then most recent game, then EPD.
- After 3 correct answers in a row an item leaves the list. A new error on that item
  (a new game or a new drill failure) brings it back.
- The board starts up to 4 plies before the position and plays them at the opponent's
  pace, so the user sees how the position arises. Retry, Show answer and the eval panel
  behave as in the normal drill.

## Non-goals and anti-goals
- The repertoire is never changed. Weak repertoire moves are only flagged.
- No spaced-repetition schedule for mistakes.
- Mistakes-drill answers do not change `drill_state`.

## Approaches
1. **Worklist built on request, plus a progress table (chosen).** Computed from `games`,
   `moves` and `drill_state` on every request. A small table stores each item's streak.
2. Copy game errors into the repertoire as branches. Rejected: it pollutes hand-made
   repertoires with lines the user never chose.
3. A full spaced-repetition copy for mistakes. Rejected: a fixed error should leave the
   list, not come back on a schedule.

## Design
- **Migration `003_mistakes.sql`:** `mistake_progress(repertoire_id, epd, answer_uci,
  streak, cleared_count)`. The primary key is the first three columns; rows cascade with
  the repertoire.
  - An item is listed while its current total count is greater than `cleared_count`.
  - When an item clears: `cleared_count := current count`, `streak := 0`.
- **Pure core `repertoire/Mistakes.{hpp,cpp}`:**
  - `collectMistakes(rep, gamePlies, drillStates)` classifies and merges the errors.
  - `applyMistakeAnswer(progress, correct, currentCount)` updates the streak.
- **Repo:** `RepertoireRepo::mistakes(id)` and `RepertoireRepo::answerMistake(id, epd,
  uci, correct)`.
  - Games used: analysed games of the current username assigned to the repertoire, plies
    1 to 20, stopping at the first gap in a game's plies.
- **API:**
  - `GET /api/repertoires/{id}/mistakes` returns `{items: [{epd, fen, answerUci,
    answerSan, count, gameCount, drillFailures, kinds, lastSeen, moves: [{uci, san}]}]}`.
    The list is capped at 50 items. `moves` runs from the initial position to the item's
    position, taken from the most recent game, or from the repertoire path for drill-only
    items.
  - `POST /api/repertoires/{id}/mistakes/answer {epd, uci, correct}` returns 204, or 404
    for an unknown repertoire.
- **Frontend:**
  - Page `/repertoires/:id/mistakes`, linked as "Mistakes" next to "Drill" in the list and
    in the editor.
  - `lib/mistakes.js` `mistakeLine(item)` returns `{fen, line}`.
  - `drillSession.start` gains a `fen` option.
  - Only the first answer for each item is posted.

## Builder's calls
- Opening window of 20 plies: the same limit the generator uses.
- 4 context plies, 3-answer clear streak, 50-item cap.
