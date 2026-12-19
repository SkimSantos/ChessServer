import { describe, expect, it } from 'vitest';
import { parseInfo } from './engine.js';

describe('parseInfo', () => {
  it('reads cp from White to move as is', () => {
    expect(parseInfo('info depth 12 seldepth 18 multipv 1 score cp 34 nodes 1 pv e2e4', 'w')).toEqual({ depth: 12, cp: 34 });
  });
  it('flips cp and mate to White POV when Black is to move', () => {
    expect(parseInfo('info depth 9 score cp 120 nodes 5', 'b')).toEqual({ depth: 9, cp: -120 });
    expect(parseInfo('info depth 20 score mate 3 pv a1a2', 'b')).toEqual({ depth: 20, mate: -3 });
    expect(parseInfo('info depth 20 score mate -2 pv a1a2', 'w')).toEqual({ depth: 20, mate: -2 });
  });
  it('ignores bounds and lines without a score', () => {
    expect(parseInfo('info depth 10 currmove e2e4 currmovenumber 1', 'w')).toBeNull();
    expect(parseInfo('info depth 10 score cp 20 lowerbound nodes 3', 'w')).toBeNull();
    expect(parseInfo('bestmove e2e4', 'w')).toBeNull();
    expect(parseInfo('info string NNUE evaluation', 'w')).toBeNull();
  });
});
