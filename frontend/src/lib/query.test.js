import { describe, expect, it } from 'vitest';
import { qs } from './query.js';

describe('qs', () => {
  it('drops empty values and encodes the rest', () => {
    expect(qs({ color: 'w', timeClass: '', family: 'Queen\'s Gambit' })).toBe('?color=w&family=Queen%27s+Gambit');
  });
  it('keeps numbers, including zero', () => {
    expect(qs({ limit: 25, offset: 0 })).toBe('?limit=25&offset=0');
  });
  it('is empty when nothing is set', () => {
    expect(qs({ color: '', timeClass: null })).toBe('');
  });
});
