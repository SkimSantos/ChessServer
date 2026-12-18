import { describe, it, expect } from 'vitest';
import { toUci, fromUci } from './uci.js';

describe('uci', () => {
  it('encodes a promotion', () => {
    expect(toUci({ from: 'e7', to: 'e8', promotion: 'q' })).toBe('e7e8q');
  });
  it('encodes a plain move and castling', () => {
    expect(toUci({ from: 'e1', to: 'g1' })).toBe('e1g1');
  });
  it('decodes a promotion', () => {
    expect(fromUci('a7a8n')).toEqual({ from: 'a7', to: 'a8', promotion: 'n' });
  });
  it('decodes a plain move without a promotion key', () => {
    expect(fromUci('e2e4')).toEqual({ from: 'e2', to: 'e4' });
  });
});
