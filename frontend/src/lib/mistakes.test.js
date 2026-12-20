import { describe, expect, it } from 'vitest';
import { mistakeLine, mistakeReasons } from './mistakes.js';
import { START_FEN, start } from './drillSession.js';

const MOVES = [
  { uci: 'e2e4', san: 'e4' }, { uci: 'e7e5', san: 'e5' },
  { uci: 'g1f3', san: 'Nf3' }, { uci: 'b8c6', san: 'Nc6' },
  { uci: 'f1c4', san: 'Bc4' }, { uci: 'f8c5', san: 'Bc5' },
];
const ITEM = { fen: 'x', moves: MOVES, answerUci: 'c2c3', answerSan: 'c3', kinds: [], gameCount: 0, drillFailures: 0 };

describe('mistakeLine', () => {
  it('replays all but the last 4 plies and drills the answer', () => {
    const { fen, before, line } = mistakeLine(ITEM);
    expect(before).toEqual(['e4', 'e5']);
    expect(fen.split(' ')[0]).toBe('rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR');
    expect(line.map((n) => n.uci)).toEqual(['g1f3', 'b8c6', 'f1c4', 'f8c5', 'c2c3']);
    expect(line.map((n) => n.isUserMove)).toEqual([false, false, false, false, true]);
    const s = start(line, { fen });
    expect(s.status).toBe('awaiting');
    expect(s.index).toBe(4);
  });

  it('starts from the initial position for short histories', () => {
    const { fen, before, line } = mistakeLine({ ...ITEM, moves: [], answerUci: 'e2e4', answerSan: 'e4' });
    expect(fen).toBe(START_FEN);
    expect(before).toEqual([]);
    expect(line).toHaveLength(1);
  });

  it('falls back to the bare position when the history is illegal', () => {
    const { fen, line } = mistakeLine({ ...ITEM, moves: [{ uci: 'e2e5', san: '?' }] });
    expect(fen).toBe('x');
    expect(line).toHaveLength(1);
  });
});

describe('mistakeReasons', () => {
  it('lists each source', () => {
    expect(mistakeReasons({ kinds: ['left_repertoire', 'drill_failure'], gameCount: 2, drillFailures: 1 })).toEqual([
      'You left your repertoire here in a game.',
      'Seen in games 2 times.',
      'Missed in the drill once.',
    ]);
  });
});
