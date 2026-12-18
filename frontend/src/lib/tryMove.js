import { Chess } from 'chess.js';
import { toUci } from './uci.js';

// Plays from->to on `fen` (promotion is always a queen). Returns null if illegal.
export function tryMove(fen, from, to) {
  try {
    const chess = new Chess(fen);
    const move = chess.move({ from, to, promotion: 'q' });
    return { uci: toUci(move), san: move.san, fen: chess.fen() };
  } catch {
    return null;
  }
}
