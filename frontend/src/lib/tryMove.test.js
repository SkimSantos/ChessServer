import { describe, it, expect } from 'vitest';
import { tryMove } from './tryMove.js';

describe('tryMove', () => {
  it('auto-queens a promotion', () => {
    const r = tryMove('8/4P2k/8/8/8/8/8/K7 w - - 0 1', 'e7', 'e8');
    expect(r.uci).toBe('e7e8q');
    expect(r.san).toMatch(/^e8=Q/);
  });
  it('encodes castling as the king move', () => {
    const r = tryMove('r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1', 'e1', 'g1');
    expect(r.uci).toBe('e1g1');
    expect(r.san).toBe('O-O');
  });
  it('returns the resulting fen', () => {
    const r = tryMove('rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1', 'e2', 'e4');
    expect(r.fen).toContain('4P3');
  });
  it('returns null for an illegal move', () => {
    expect(tryMove('rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1', 'e2', 'e5')).toBeNull();
  });
  it('returns null when moving the wrong side', () => {
    expect(tryMove('rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1', 'e2', 'e4')).toBeNull();
  });
});
