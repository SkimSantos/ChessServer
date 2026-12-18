import { Chess } from 'chess.js';

export function clampPly(ply, count) {
  return Math.max(0, Math.min(count, ply));
}

export function stepPly(ply, delta, count) {
  return clampPly(ply + delta, count);
}

const START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1';

// Position after `ply` moves (0 = start).
export function fenAtPly(moves, ply) {
  if (!moves || moves.length === 0) return START;
  const p = clampPly(ply, moves.length);
  if (p < moves.length) return moves[p].fenBefore;
  const last = moves[moves.length - 1];
  try {
    const c = new Chess(last.fenBefore);
    c.move({ from: last.uci.slice(0, 2), to: last.uci.slice(2, 4), promotion: last.uci[4] });
    return c.fen();
  } catch {
    return last.fenBefore;
  }
}

export function isBlackColor(c) {
  return typeof c === 'string' && c.toLowerCase().startsWith('b');
}
