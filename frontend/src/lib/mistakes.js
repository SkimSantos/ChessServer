import { Chess } from 'chess.js';
import { START_FEN } from './drillSession.js';
import { fromUci } from './uci.js';

export const CONTEXT_PLIES = 4;

// Drill line for a mistakes item: up to CONTEXT_PLIES moves before the position, played as
// opponent moves, then the answer as the one user move. `before` are the SANs already on the
// board at `fen`. Falls back to the bare position if the history does not replay.
export function mistakeLine(item) {
  const moves = item.moves || [];
  const cut = Math.max(0, moves.length - CONTEXT_PLIES);
  const answerNode = { id: 'answer', uci: item.answerUci, san: item.answerSan, isUserMove: true };
  try {
    const chess = new Chess(START_FEN);
    for (const m of moves.slice(0, cut)) chess.move(fromUci(m.uci));
    const context = moves.slice(cut).map((m, i) => ({ id: `ctx${i}`, uci: m.uci, san: m.san, isUserMove: false }));
    const probe = new Chess(chess.fen());
    for (const m of context) probe.move(fromUci(m.uci));
    return { fen: chess.fen(), before: moves.slice(0, cut).map((m) => m.san), line: [...context, answerNode] };
  } catch {
    return { fen: item.fen, before: moves.map((m) => m.san), line: [answerNode] };
  }
}

function times(n) {
  return n === 1 ? 'once' : `${n} times`;
}

// Why the item is on the list, one short sentence per source.
export function mistakeReasons(item) {
  const kinds = item.kinds || [];
  const out = [];
  if (kinds.includes('left_repertoire')) out.push('You left your repertoire here in a game.');
  if (kinds.includes('weak_repertoire_move')) out.push('Your repertoire move here was a mistake in a game; consider changing it.');
  if (kinds.includes('game_mistake')) out.push('You made a mistake here in a game.');
  if (item.gameCount > 0) out.push(`Seen in games ${times(item.gameCount)}.`);
  if (item.drillFailures > 0) out.push(`Missed in the drill ${times(item.drillFailures)}.`);
  return out;
}
