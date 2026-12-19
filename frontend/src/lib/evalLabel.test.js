import { describe, expect, it } from 'vitest';
import { evalLabel } from './evalLabel.js';

describe('evalLabel', () => {
  it('describes centipawn scores from White POV', () => {
    expect(evalLabel({ cp: 0 })).toMatchObject({ text: '0.0', detail: 'Equal', whitePct: 50 });
    expect(evalLabel({ cp: 49 }).detail).toBe('Equal');
    expect(evalLabel({ cp: 120 })).toMatchObject({ text: '+1.2', detail: 'White is slightly better' });
    expect(evalLabel({ cp: -150 })).toMatchObject({ text: '-1.5', detail: 'Black is better' });
    expect(evalLabel({ cp: 400 }).detail).toBe('White is winning');
    expect(evalLabel({ cp: 300 }).whitePct).toBeGreaterThan(50);
    expect(evalLabel({ cp: -300 }).whitePct).toBeLessThan(50);
  });
  it('describes mates and finished games', () => {
    expect(evalLabel({ mate: 3 })).toEqual({ text: 'M3', detail: 'White mates in 3', whitePct: 100 });
    expect(evalLabel({ mate: -1 })).toEqual({ text: '-M1', detail: 'Black mates in 1', whitePct: 0 });
    expect(evalLabel({ result: '0-1' })).toEqual({ text: '0-1', detail: 'Checkmate · Black wins', whitePct: 0 });
    expect(evalLabel({ result: '1/2' })).toEqual({ text: '½-½', detail: 'Draw', whitePct: 50 });
  });
});
