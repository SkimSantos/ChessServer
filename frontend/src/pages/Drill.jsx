import { useCallback, useEffect, useRef, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { apiGet, apiPost } from '../api.js';
import Board from '../components/Board.jsx';
import EvalPanel from '../components/EvalPanel.jsx';
import MoveList from '../components/MoveList.jsx';
import { advance, answer, continueAfterCorrection, retry, start } from '../lib/drillSession.js';

const OPPONENT_DELAY_MS = 400;
const CORRECTION_COLOR = '#e05252';

export default function Drill() {
  const { id } = useParams();
  const [session, setSession] = useState(null);
  const [empty, setEmpty] = useState(false);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [color, setColor] = useState('w');
  const [posting, setPosting] = useState(false);
  const [reveal, setReveal] = useState(false);
  const requestId = useRef(0);

  const load = useCallback(async () => {
    const rid = ++requestId.current;
    setLoading(true);
    setError('');
    setSession(null);
    setEmpty(false);
    try {
      const [list, next] = await Promise.all([
        apiGet('/api/repertoires'),
        apiGet(`/api/repertoires/${id}/drill/next`),
      ]);
      if (rid !== requestId.current) return;
      const rep = (Array.isArray(list) ? list : []).find((r) => String(r.id) === String(id));
      setColor(rep ? rep.color : 'w');
      const line = (next && next.line) || [];
      if (line.length === 0) setEmpty(true);
      else setSession(start(line, { auto: false }));
    } catch (err) {
      if (rid === requestId.current) setError(err.message);
    } finally {
      if (rid === requestId.current) setLoading(false);
    }
  }, [id]);

  useEffect(() => { load(); }, [load]);

  // Opponent moves are paced here so the user can follow them.
  const status = session && session.status;
  const index = session && session.index;
  useEffect(() => {
    if (status !== 'opponent') return undefined;
    const t = setTimeout(() => setSession((s) => s && advance(s)), OPPONENT_DELAY_MS);
    return () => clearTimeout(t);
  }, [status, index]);

  function onMove(uci) {
    if (!session || session.status !== 'awaiting') return false;
    const { state, result } = answer(session, uci, { auto: false });
    if (!result) return false;
    setSession(state);
    if (result.retry) return result.correct;  // only the first answer is recorded
    setPosting(true);
    apiPost(`/api/repertoires/${id}/drill/answer`, result)
      .catch((err) => setError(err.message))
      .finally(() => setPosting(false));
    return result.correct;
  }

  // A new position hides the answer again.
  useEffect(() => { setReveal(false); }, [status, index]);

  const arrows = reveal && session && session.correction
    ? [{ from: session.correction.from, to: session.correction.to, color: CORRECTION_COLOR }]
    : [];

  return (
    <div className="page">
      <h1>Drill</h1>
      {loading && <p className="muted">Loading…</p>}
      {error && <p className="error" role="alert">{error}</p>}
      {!loading && !error && empty && (
        <div className="card stack">
          <p className="muted">Nothing to drill. Add moves to this repertoire first.</p>
          <Link to={`/repertoires/${id}`}>Open the editor</Link>
        </div>
      )}
      {session && (
        <div className="layout-board">
          <Board
            fen={session.fen}
            orientation={color === 'b' ? 'black' : 'white'}
            interactive={session.status === 'awaiting'}
            arrows={arrows}
            onMove={onMove}
          />
          <div className="card stack">
            <EvalPanel fen={session.fen} />
            <MoveList sans={session.line.slice(0, session.index).map((n) => n.san)} emptyText="The line starts from the initial position." />
            {session.status === 'awaiting' && <p className="drill-status">{session.retryIndex === session.index ? 'Try again' : 'Your move'}</p>}
            {session.status === 'opponent' && <p className="drill-status muted">Opponent plays…</p>}
            {session.status === 'showing' && (
              <>
                <p className="drill-status drill-status--wrong">
                  {reveal ? 'The arrow shows the repertoire move.' : 'Not the repertoire move.'}
                </p>
                <div className="row">
                  <button type="button" className="btn btn--primary" onClick={() => setSession((s) => retry(s))}>Retry</button>
                  {!reveal && <button type="button" className="btn btn--secondary" onClick={() => setReveal(true)}>Show answer</button>}
                  <button type="button" className="btn btn--secondary" onClick={() => setSession((s) => continueAfterCorrection(s, { auto: false }))}>Continue</button>
                </div>
              </>
            )}
            {session.status === 'done' && (
              <>
                <p className="drill-status drill-status--done">Line complete</p>
                <button type="button" className="btn btn--primary" onClick={load} disabled={posting}>Next line</button>
              </>
            )}
          </div>
        </div>
      )}
    </div>
  );
}
