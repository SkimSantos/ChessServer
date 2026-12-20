import { useEffect, useState } from 'react';
import { Chess } from 'chess.js';
import { analyse } from '../lib/engine.js';
import { evalLabel } from '../lib/evalLabel.js';

// Finished positions are scored without the engine; otherwise null.
function terminalScore(fen) {
  try {
    const chess = new Chess(fen);
    if (chess.isCheckmate()) return { result: chess.turn() === 'w' ? '0-1' : '1-0' };
    if (chess.isDraw() || chess.isStalemate()) return { result: '1/2' };
  } catch {
    // unreadable FEN: let the engine try
  }
  return null;
}

export function useEval(fen) {
  const [state, setState] = useState({ score: null, failed: false });
  useEffect(() => {
    if (!fen) {
      setState({ score: null, failed: false });
      return undefined;
    }
    const done = terminalScore(fen);
    if (done) {
      setState({ score: done, failed: false });
      return undefined;
    }
    setState({ score: null, failed: false });
    return analyse(
      fen,
      (score) => setState({ score, failed: false }),
      () => setState({ score: null, failed: true }),
    );
  }, [fen]);
  return state;
}

// Text form: "+1.2 · White is slightly better · depth 14". `ev` comes from useEval.
export function EvalText({ ev }) {
  const { score, failed } = ev;
  if (failed) return <p className="eval eval--off muted slot-status">Engine unavailable</p>;
  if (!score) return <p className="eval muted slot-status">Evaluating…</p>;
  const { text, detail } = evalLabel(score);
  return (
    <p className="eval eval__text slot-status" aria-live="polite">
      <strong>{text}</strong> · {detail}
      {score.depth !== undefined && <span className="muted"> · depth {score.depth}</span>}
    </p>
  );
}

// Vertical bar beside the board; White's share grows from the bottom when White is at the bottom.
export function EvalBar({ ev, orientation = 'white' }) {
  const pct = ev.score ? evalLabel(ev.score).whitePct : 50;
  return (
    <div className={`eval-bar${orientation === 'black' ? ' eval-bar--flipped' : ''}`} aria-hidden="true">
      <div className="eval-bar__white" style={{ height: `${pct}%` }} />
    </div>
  );
}
