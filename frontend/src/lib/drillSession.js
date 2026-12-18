import { Chess } from 'chess.js';
import { fromUci } from './uci.js';

function play(fen, uci) {
  const chess = new Chess(fen);
  chess.move(fromUci(uci));
  return chess.fen();
}

// Plays one opponent node (no delay here; the page schedules the pacing).
export function advance(state) {
  if (state.status !== 'opponent') return state;
  const node = state.line[state.index];
  return settle({ ...state, fen: play(state.fen, node.uci), index: state.index + 1 }, false);
}

// Moves to the next resting status. auto=true plays all opponent nodes at once.
function settle(state, auto) {
  let s = state;
  for (;;) {
    if (s.index >= s.line.length) return { ...s, status: 'done' };
    if (s.line[s.index].isUserMove) return { ...s, status: 'awaiting' };
    if (!auto) return { ...s, status: 'opponent' };
    s = { ...s, fen: play(s.fen, s.line[s.index].uci), index: s.index + 1 };
  }
}

export const START_FEN = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1';

// line: [RepNode] root to leaf. opts.auto=false pauses on each opponent node (status "opponent").
export function start(line, { auto = true } = {}) {
  return settle({ line, fen: START_FEN, index: 0, status: 'awaiting' }, auto);
}

export function answer(state, uci, { auto = true } = {}) {
  if (state.status !== 'awaiting') return { state, result: null };
  const node = state.line[state.index];
  if (uci !== node.uci) {
    const { from, to } = fromUci(node.uci);
    return {
      state: { ...state, status: 'showing', correction: { from, to } },
      result: { nodeId: node.id, correct: false },
    };
  }
  const next = settle({ ...state, fen: play(state.fen, node.uci), index: state.index + 1 }, auto);
  return { state: next, result: { nodeId: node.id, correct: true } };
}

export function continueAfterCorrection(state, { auto = true } = {}) {
  if (state.status !== 'showing') return state;
  const { correction, ...rest } = state;
  const node = state.line[state.index];
  return settle({ ...rest, fen: play(state.fen, node.uci), index: state.index + 1 }, auto);
}
