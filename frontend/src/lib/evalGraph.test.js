import { describe, it, expect } from 'vitest';
import { clampEval, evalValue, graphPoints, plyFromX } from './evalGraph.js';

describe('evalGraph', () => {
  it('clamps to +-1000', () => {
    expect(clampEval(2500)).toBe(1000);
    expect(clampEval(-5000)).toBe(-1000);
    expect(clampEval(37)).toBe(37);
  });
  it('maps mate to +-1000', () => {
    expect(evalValue(0, 3)).toBe(1000);
    expect(evalValue(0, -2)).toBe(-1000);
    expect(evalValue(120, null)).toBe(120);
  });
  it('maps points to White view, white better at top', () => {
    const moves = [
      { evalBefore: 0, mateBefore: null, evalAfter: 1000, mateAfter: null },
      { evalBefore: -1000, mateBefore: null, evalAfter: null, mateAfter: -1 },
    ];
    const pts = graphPoints(moves, 200, 100);
    expect(pts).toHaveLength(3);
    expect(pts[0]).toMatchObject({ x: 0, y: 50 });
    expect(pts[1]).toMatchObject({ x: 100, y: 0 });
    // Black's move, mover mated (-1) => White better => top
    expect(pts[2]).toMatchObject({ x: 200, y: 0 });
  });
  it('plots a Black-better reply below the midline', () => {
    const moves = [
      { evalBefore: 0, mateBefore: null, evalAfter: 0, mateAfter: null },
      { evalBefore: 0, mateBefore: null, evalAfter: 300, mateAfter: null },
    ];
    const pts = graphPoints(moves, 200, 100);
    expect(pts[2].value).toBe(-300);
    expect(pts[2].y).toBeGreaterThan(50);
  });
  it('maps x to a clamped ply', () => {
    expect(plyFromX(-5, 100, 10)).toBe(0);
    expect(plyFromX(500, 100, 10)).toBe(10);
    expect(plyFromX(50, 100, 10)).toBe(5);
  });
});
