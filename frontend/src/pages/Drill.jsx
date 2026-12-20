import { useCallback, useEffect, useRef, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { apiGet, apiPost } from '../api.js';
import ActionBar from '../components/ActionBar.jsx';
import BoardArea from '../components/BoardArea.jsx';
import { EvalText, useEval } from '../components/Eval.jsx';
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

  const ev = useEval(session ? session.fen : null);
  const showing = !!session && session.status === 'showing';
  const done = !!session && session.status === 'done';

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
          <BoardArea
            ev={ev}
            fen={session.fen}
            orientation={color === 'b' ? 'black' : 'white'}
            interactive={session.status === 'awaiting'}
            arrows={arrows}
            onMove={onMove}
          />
          <div className="card stack board-side">
            <EvalText ev={ev} />
            <MoveList sans={session.line.slice(0, session.index).map((n) => n.san)} emptyText="The line starts from the initial position." />
            {session.status === 'awaiting' && <p className="drill-status slot-status">{session.retryIndex === session.index ? 'Try again' : 'Your move'}</p>}
            {session.status === 'opponent' && <p className="drill-status muted slot-status">Opponent plays…</p>}
            {showing && (
              <p className="drill-status drill-status--wrong slot-status">
                {reveal ? 'The arrow shows the repertoire move.' : 'Not the repertoire move.'}
              </p>
            )}
            {done && <p className="drill-status drill-status--done slot-status">Line complete</p>}
            <ActionBar
              actions={[
                { icon: 'retry', label: 'Retry', primary: true, hidden: !showing, onClick: () => setSession((s) => retry(s)) },
                { icon: 'eye', label: 'Show answer', hidden: !showing || reveal, onClick: () => setReveal(true) },
                { icon: 'forward', label: 'Continue', hidden: !showing, onClick: () => setSession((s) => continueAfterCorrection(s, { auto: false })) },
                { icon: 'next', label: 'Next line', primary: true, hidden: !done, disabled: posting, onClick: load },
              ]}
            />
          </div>
        </div>
      )}
    </div>
  );
}
