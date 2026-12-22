# Stats tab

## Intent
One place to see how accurate the user is in their chess.com games and in this site's
training (puzzles, drill, mistakes drill). Accuracy is wrong moves versus correct moves over
only the last X moves, so the number reflects current form. Errors are grouped by type
(option B).

## Approaches
1. One `training_moves` log for every training move (chosen): one query serves "last X"
   across sources, and a new mode is just a new source value.
2. A log per mode: rejected, because "last X" would need several queries stitched together.

## Design (approved)
- **Window:** last 50, 100, 250 or 500 moves, default 100. `GET /api/stats?last=N`; any
  other N gives 400.
- **chess.com section:** the user's last N graded moves in analysed games, newest first.
  - correct = `ok`, inaccuracies separate, wrong = mistake or blunder.
  - Errors by phase: endgame when at most 6 pieces other than kings and pawns remain;
    otherwise opening for plies 1 to 20, middlegame after that.
- **Training section:** last N moves for each source (`puzzle`, `drill`, `mistakes`),
  correct vs wrong.
  - Puzzle errors grouped by tactic motif (or "other").
  - Drill and mistakes-drill errors, over the last N moves of the two combined, grouped by
    (repertoire, line). The line is the first 6 plies leading to the position, e.g.
    "1. e4 e5 2. Nf3"; "Start" if there are none.
  - Only groups with errors are listed, at most 10, most errors first.
- **Logging:** the first try only, as recorded today. Retries are not logged.
  - Puzzle: the attempt POST gains `correctMoves`. The server logs that many correct rows
    (at most the number of user moves in the solution), plus one wrong row if not solved
    (a give-up counts as wrong).
  - Drill answer: one row.
  - Mistakes answer: one row.
- **Table:** `training_moves(id, source, correct, at, repertoire_id, group_key)`.
  `repertoire_id` is set to null if the repertoire is deleted.
- **UI:**
  - A Stats tab with a chart icon, the 6th tab on mobile, and a selector at the top.
  - A chess.com card with a correct/inaccuracy/wrong bar and the phase table.
  - Training cards for Puzzles, Drill and Mistakes drill.
  - A motif table, and a line table that links to that repertoire's Mistakes drill.

## Non-goals
- No backfill: puzzle attempts and drill totals from before this change are not counted.
- No duplication of the Dashboard's opening, timing and tactics insights.
