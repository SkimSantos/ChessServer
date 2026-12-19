import { describe, expect, it } from 'vitest';
import { applyAutoReply, canRetry, giveUp, retry, solutionArrows, start, userMove } from './puzzleSession.js';

const FORK = { fen: 'r3k3/8/8/1N6/8/8/8/4K3 w - - 0 1', solution: ['b5c7', 'e8d7', 'c7a8'] };

describe('puzzleSession', () => {
  it('solves 2-move puzzle', () => {
    let s = start(FORK);
    expect(s.status).toBe('playing');
    s = userMove(s, 'b5c7');
    expect(s.status).toBe('playing');
    expect(s.autoReply).toBe('e8d7');
    s = applyAutoReply(s);
    expect(s.autoReply).toBeUndefined();
    s = userMove(s, 'c7a8');
    expect(s.status).toBe('solved');
  });

  it('wrong move fails', () => {
    expect(userMove(start(FORK), 'b5d6').status).toBe('failed');
  });

  it('promotion compares full uci', () => {
    const p = { fen: '8/P6k/8/8/8/8/8/K7 w - - 0 1', solution: ['a7a8q'] };
    expect(userMove(start(p), 'a7a8n').status).toBe('failed');
    expect(userMove(start(p), 'a7a8q').status).toBe('solved');
  });

  it('ignores moves while a reply is pending or after the end', () => {
    const s = userMove(start(FORK), 'b5c7');
    expect(userMove(s, 'c7a8')).toBe(s);
  });

  it('ignores moves after solved or failed', () => {
    const failed = userMove(start(FORK), 'b5d6');
    expect(userMove(failed, 'b5c7')).toBe(failed);
    const p = { fen: '8/P6k/8/8/8/8/8/K7 w - - 0 1', solution: ['a7a8q'] };
    const solved = userMove(start(p), 'a7a8q');
    expect(userMove(solved, 'a8a7')).toBe(solved);
  });

  it('giveUp fails and solutionArrows lists remaining moves', () => {
    let s = userMove(start(FORK), 'b5c7');
    s = applyAutoReply(s);
    expect(solutionArrows(s)).toEqual([{ from: 'c7', to: 'a8', color: '#4f9d69' }]);
    expect(giveUp(s).status).toBe('failed');
    expect(solutionArrows(start(FORK)).map((a) => a.color)).toEqual(['#4f9d69', '#9aa1ab', '#4f9d69']);
  });

  it('retry after a wrong move resumes at the same position and remembers it', () => {
    const failed = userMove(applyAutoReply(userMove(start(FORK), 'b5c7')), 'c7e6');
    expect(failed.status).toBe('failed');
    expect(canRetry(failed)).toBe(true);
    const again = retry(failed);
    expect(again.status).toBe('playing');
    expect(again.fen).toBe(failed.fen);
    expect(again.index).toBe(2);
    const solved = userMove(again, 'c7a8');
    expect(solved.status).toBe('solved');
    expect(solved.retried).toBe(true);
  });

  it('no retry after giving up or solving', () => {
    const gaveUp = giveUp(start(FORK));
    expect(canRetry(gaveUp)).toBe(false);
    expect(retry(gaveUp)).toBe(gaveUp);
    expect(canRetry(start(FORK))).toBe(false);
  });
});
