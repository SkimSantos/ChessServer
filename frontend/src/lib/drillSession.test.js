import { describe, expect, it } from 'vitest';
import { advance, answer, continueAfterCorrection, retry, start } from './drillSession.js';

const AFTER_E4 = 'rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1';
const BLACK_LINE = [
  { id: 1, uci: 'e2e4', isUserMove: false },
  { id: 2, uci: 'c7c6', isUserMove: true },
];

describe('drillSession', () => {
  it('drill auto-plays opponent first', () => {
    const s = start(BLACK_LINE);
    expect(s.fen.split(' ').slice(0, 2).join(' ')).toBe(AFTER_E4.split(' ').slice(0, 2).join(' '));
    expect(s.status).toBe('awaiting');
  });

  it('correct answer advances', () => {
    const { state, result } = answer(start(BLACK_LINE), 'c7c6');
    expect(result).toEqual({ nodeId: 2, correct: true });
    expect(state.status).toBe('done');
  });

  it('wrong answer shows correction', () => {
    const { state, result } = answer(start(BLACK_LINE), 'e7e5');
    expect(result).toEqual({ nodeId: 2, correct: false });
    expect(state.status).toBe('showing');
    expect(state.correction).toEqual({ from: 'c7', to: 'c6' });
  });

  it('continueAfterCorrection plays the right move and finishes', () => {
    const wrong = answer(start(BLACK_LINE), 'e7e5').state;
    const s = continueAfterCorrection(wrong);
    expect(s.status).toBe('done');
    expect(s.correction).toBeUndefined();
    expect(s.fen).toContain('/2p5/');
  });

  it('white line: user first, then opponent auto-plays, ignores answers when not awaiting', () => {
    const line = [
      { id: 1, uci: 'e2e4', isUserMove: true },
      { id: 2, uci: 'e7e5', isUserMove: false },
      { id: 3, uci: 'g1f3', isUserMove: true },
    ];
    let s = start(line);
    expect(s.status).toBe('awaiting');
    s = answer(s, 'e2e4').state;
    expect(s.status).toBe('awaiting');
    expect(s.index).toBe(2);
    expect(answer({ ...s, status: 'done' }, 'g1f3').result).toBeNull();
  });

  it('manual mode pauses on opponent nodes until advanced', () => {
    const s = start(BLACK_LINE, { auto: false });
    expect(s.status).toBe('opponent');
  });

  it('empty line is done', () => {
    expect(start([]).status).toBe('done');
  });

  it('advance plays one opponent node then awaits the user', () => {
    const s = advance(start(BLACK_LINE, { auto: false }));
    expect(s.status).toBe('awaiting');
    expect(s.index).toBe(1);
    expect(s.fen).toContain('4P3');
  });

  it('continueAfterCorrection with auto:false pauses on the next opponent node', () => {
    const line = [
      { id: 1, uci: 'e2e4', isUserMove: true },
      { id: 2, uci: 'e7e5', isUserMove: false },
    ];
    const wrong = answer(start(line), 'd2d4').state;
    expect(wrong.status).toBe('showing');
    const s = continueAfterCorrection(wrong, { auto: false });
    expect(s.status).toBe('opponent');
    expect(advance(s).status).toBe('done');
  });

  it('retry restores the position and marks later answers as retries', () => {
    const wrong = answer(start(BLACK_LINE), 'e7e5').state;
    const again = retry(wrong);
    expect(again.status).toBe('awaiting');
    expect(again.correction).toBeUndefined();
    expect(again.fen).toBe(wrong.fen);
    const second = answer(again, 'd7d5');
    expect(second.result).toEqual({ nodeId: 2, correct: false, retry: true });
    expect(second.state.status).toBe('showing');
    const right = answer(retry(second.state), 'c7c6');
    expect(right.result).toEqual({ nodeId: 2, correct: true, retry: true });
    expect(right.state.status).toBe('done');
    expect(retry(right.state)).toBe(right.state);
  });
});
