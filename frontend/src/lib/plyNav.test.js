import { describe, it, expect } from 'vitest';
import { clampPly, stepPly, fenAtPly } from './plyNav.js';

const moves = [
  { fenBefore: 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1', uci: 'e2e4' },
  { fenBefore: 'rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1', uci: 'e7e5' },
];

describe('plyNav', () => {
  it('clamps at 0..length', () => {
    expect(clampPly(-3, 2)).toBe(0);
    expect(clampPly(9, 2)).toBe(2);
    expect(stepPly(2, 1, 2)).toBe(2);
    expect(stepPly(0, -1, 2)).toBe(0);
    expect(stepPly(1, 1, 2)).toBe(2);
  });
  it('computes fen at ply, including final position', () => {
    expect(fenAtPly(moves, 1)).toBe(moves[1].fenBefore);
    expect(fenAtPly(moves, 2)).toContain('4p3');
  });
});
