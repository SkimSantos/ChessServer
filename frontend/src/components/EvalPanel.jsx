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

function useEval(fen) {
  const [state, setState] = useState({ score: null, failed: false });
  useEffect(() => {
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

// Live engine evaluation of `fen`, from White's point of view.
export default function EvalPanel({ fen }) {
  const { score, failed } = useEval(fen);
  if (failed) return <p className="eval eval--off muted">Engine unavailable</p>;
  if (!score) return <p className="eval muted">Evaluating…</p>;
  const { text, detail, whitePct } = evalLabel(score);
  return (
    <div className="eval" aria-live="polite">
      <div className="eval__bar" aria-hidden="true">
        <div className="eval__white" style={{ width: `${whitePct}%` }} />
      </div>
      <p className="eval__text">
        <strong>{text}</strong> · {detail}
        {score.depth !== undefined && <span className="muted"> · depth {score.depth}</span>}
      </p>
    </div>
  );
}
