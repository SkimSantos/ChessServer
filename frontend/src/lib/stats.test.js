import { describe, expect, it } from 'vitest';
import { pct, tallySegments } from './stats.js';

describe('stats', () => {
  it('rounds percentages and handles empty totals', () => {
    expect(pct(1, 3)).toBe(33);
    expect(pct(2, 3)).toBe(67);
    expect(pct(5, 0)).toBe(0);
  });

  it('builds bar segments without empty parts', () => {
    expect(tallySegments({ moves: 0 })).toEqual([]);
    expect(tallySegments({ moves: 4, correct: 3, inaccuracies: 0, wrong: 1 })).toEqual([
      { key: 'correct', value: 3, pct: 75 },
      { key: 'wrong', value: 1, pct: 25 },
    ]);
  });
});
