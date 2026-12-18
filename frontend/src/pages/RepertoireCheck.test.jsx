import { describe, expect, it } from 'vitest';
import { summarySentence } from './RepertoireCheck.jsx';

describe('summarySentence', () => {
  it('includes counts and the most common exit as a move number', () => {
    const s = summarySentence({ userDeviations: 4, opponentNew: 2, mostCommon: { ply: 7, family: 'Sicilian', count: 3 } });
    expect(s).toContain('first in 4 games');
    expect(s).toContain('off-book in 2');
    expect(s).toContain('move 4 in the Sicilian (3 games)');
  });
  it('omits the most common exit when absent, and handles no summary', () => {
    expect(summarySentence({ userDeviations: 0, opponentNew: 0, mostCommon: null })).not.toContain('Most common');
    expect(summarySentence(null)).toBe('');
  });
});
