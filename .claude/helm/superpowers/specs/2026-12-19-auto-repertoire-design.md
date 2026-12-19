# Auto-generated repertoires — design

## Intent
After the user's games are imported and analysed, they can click a button to build a repertoire
from their own games. Each position in the tree gets the move they play most often. A line ends at
their first misplay, and the engine's best move goes in its place. The result is the user's real
repertoire with their errors fixed, ready to drill and check.

## Goals
- One action produces repertoires from analysed games. Two modes, chosen by the user:
  - **By colour** (default, the one the user will use most): one repertoire for White and one for Black.
  - **By opening family**: one repertoire per (`opening_family`, colour).
- A configurable misplay threshold: **mistake or worse** (default) or **inaccuracy or worse**.
- Generated trees work with the existing editor, drill, check and game assignment unchanged.

## Non-goals
- Generating automatically when an import finishes. It is a button only.
- New engine searches. Only grades and `best_uci` that analysis already stored are used.
- Merging into repertoires the user built by hand.

## Anti-goals
- Overwriting or touching a hand-made repertoire.
- Leaving a half-built tree behind after a failure.

## Approaches
1. **Backend generator (picked).** A pure tree builder plus a single transactional save behind one
   endpoint. It is fast, atomic, and unit-testable.
2. Frontend generator calling `POST /moves` once per node. Rejected: hundreds of requests, a
   failure halfway leaves a partial tree, and every call triggers a reassign.
3. Generating when an import finishes. Rejected: the user wants a button with options.

## Algorithm (pure function)
Input: for each analysed game of the current username with the given colour (and family, in family
mode), the first 20 plies from `moves` (`ply`, `san`, `uci`, `fen_before`, `grade`, `best_uci`),
plus the game's `end_time`.

The tree is built by **path** (the sequence of moves from the start), not by position, which
matches how `rep_nodes` is structured. Start at the root with every game:
- **User to move:** group the games by the move they played. Pick the most frequent one (tie: the
  most recent game, then the lowest uci). It counts as a misplay if its grade, across the games
  that played it, meets the threshold. The *worst* grade seen is used (my call: it is the
  conservative choice, and grades of the same move only differ through engine noise).
  - Not a misplay: add it as the main move and continue with those games only. Games that played
    another move drop out.
  - Misplay: add `best_uci` (the one stored on the worst-graded row) as the main move and **end
    the line**. If `best_uci` is empty or illegal, end the line before this ply.
- **Opponent to move:** add every reply played in **at least 2** of the games that reach this
  position, and recurse into each one with its games.
- Stop when fewer than 2 games reach the position, or at ply 20.

Output: a list of nodes (parent index, uci, san, epd_before, fen_after, is_user_move, is_main).
SAN and FEN are recomputed with `chess.hpp` from the start position, as `addMove` does.

Constants for now (my call): `minGames = 2`, `maxPlies = 20`. In family mode, a family with fewer
than 2 games, or `opening_family` null or `'Unknown'`, is skipped. Empty trees are not saved.

## Persistence
- Migration `002_generated.sql`: `alter table repertoires add column generated boolean not null default false`.
- Names: `Auto: White` / `Auto: Black`, and `Auto: <family> (White|Black)` in family mode.
- Under `lockMutations()`, in one transaction: for each tree, delete the generated repertoire with
  that name (`generated = true` only), insert the new repertoire with `generated = true`, then
  insert its nodes. After commit, run `reassignAll()`.
- Regenerating in one mode replaces only the repertoires whose names that run produces. The other
  mode's repertoires stay.
- Drill progress on a replaced generated repertoire is lost (its nodes are recreated). Accepted.

## API
`POST /api/repertoires/generate` with body `{ "mode": "color" | "family", "threshold": "mistake" | "inaccuracy" }`.
Both fields are optional (defaults `color`, `mistake`); invalid values get 400. The response is
`{ "created": [{id, name, color, nodes}], "pendingGames": n }`, where `pendingGames` counts the
username's games that are not yet `analyzed`. No username configured gives 400.

`GET /api/repertoires` additionally returns `generated` for each item.

## UI (Repertoires page)
A "Generate from my games" card with a Mode select (By colour / By opening), a Misplay select
(Mistake or worse / Inaccuracy or worse), and a Generate button. While running, the button is
disabled. Afterwards it shows "Created N repertoires", plus "M games still waiting for analysis"
when M > 0. The list then reloads, and generated items show an "auto" tag.

## Tests
- Generator unit tests on fixture rows: picks the most frequent user move; tie-breaks; misplay
  inserts `best_uci` and ends the line; both thresholds; opponent replies below 2 games are cut;
  stops at 20 plies; family grouping and skipping.
- Repo test: regenerate replaces only `generated` repertoires with matching names, and leaves a
  hand-made `Auto: White` alone.

## Left to the builder
File layout inside `backend/src/repertoire/`, query shape, and the frontend component structure.
