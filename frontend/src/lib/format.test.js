import { describe, it, expect } from 'vitest';
import { formatDate, resultLabel } from './format.js';

describe('format', () => {
  it('parses ISO dates and blanks invalid ones', () => {
    expect(formatDate('2026-03-05T12:00:00Z')).not.toBe('');
    expect(formatDate('garbage')).toBe('');
    expect(formatDate(null)).toBe('');
  });
  it('labels results', () => {
    expect(resultLabel('W')).toBe('Win');
    expect(resultLabel('L')).toBe('Loss');
    expect(resultLabel('D')).toBe('Draw');
  });
});
