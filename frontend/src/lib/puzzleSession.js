import { Chess } from 'chess.js';
import { fromUci } from './uci.js';

const USER_COLOR = '#4f9d69';
const REPLY_COLOR = '#9aa1ab';

function play(fen, uci) {
  const chess = new Chess(fen);
  chess.move(fromUci(uci));
  return chess.fen();
}

// puzzle: {fen, solution: [uci...]}; solution[0] is the user's move, replies alternate.
export function start(puzzle) {
  return { fen: puzzle.fen, solution: puzzle.solution, index: 0, status: 'playing' };
}

export function userMove(state, uci) {
  if (state.status !== 'playing' || state.autoReply) return state;
  if (uci !== state.solution[state.index]) return { ...state, status: 'failed', missed: true };
  const fen = play(state.fen, uci);
  const index = state.index + 1;
  if (index >= state.solution.length) return { ...state, fen, index, status: 'solved' };
  return { ...state, fen, index, autoReply: state.solution[index] };
}

export function applyAutoReply(state) {
  if (!state.autoReply) return state;
  const { autoReply, ...rest } = state;
  return { ...rest, fen: play(state.fen, autoReply), index: state.index + 1 };
}

export function giveUp(state) {
  return state.status === 'playing' || canRetry(state) ? { ...state, status: 'failed', missed: false, gaveUp: true } : state;
}

// A wrong move (not giving up) can be retried from the same position.
export function canRetry(state) {
  return state.status === 'failed' && state.missed === true;
}

export function retry(state) {
  if (!canRetry(state)) return state;
  return { ...state, status: 'playing', missed: false, retried: true };
}

// Arrows for the remaining solution moves; user moves in the accent colour.
export function solutionArrows(state) {
  const arrows = [];
  for (let i = state.index; i < state.solution.length; i += 1) {
    const { from, to } = fromUci(state.solution[i]);
    const isUser = (i - state.index) % 2 === 0 !== Boolean(state.autoReply);
    arrows.push({ from, to, color: isUser ? USER_COLOR : REPLY_COLOR });
  }
  return arrows;
}
