import { describe, it, expect } from 'vitest';
import { bucketLabel, fillBuckets } from './histogram.js';

describe('histogram', () => {
  it('labels bucket 15 as 15+', () => {
    expect(bucketLabel(15)).toBe('15+');
    expect(bucketLabel(3)).toBe('3');
  });
  it('fills all 16 buckets', () => {
    const b = fillBuckets([{ movesAfterExit: 2, firstMistakes: 4 }], 'firstMistakes');
    expect(b).toHaveLength(16);
    expect(b[2].value).toBe(4);
    expect(b[15].label).toBe('15+');
  });
});
