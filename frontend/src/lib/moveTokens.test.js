import { describe, expect, it } from 'vitest';
import { moveTokens } from './moveTokens.js';

describe('moveTokens', () => {
  it('numbers from the start position', () => {
    expect(moveTokens(['e4', 'c6', 'd4'], 1)).toEqual(['1. e4', 'c6', '2. d4']);
  });
  it('starts with an ellipsis on a black ply', () => {
    expect(moveTokens(['Nf6', 'e5'], 6)).toEqual(['3... Nf6', '4. e5']);
  });
  it('handles no moves', () => {
    expect(moveTokens([], 1)).toEqual([]);
  });
});
