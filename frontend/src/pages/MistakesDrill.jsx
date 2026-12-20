import { useCallback, useEffect, useRef, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { apiGet, apiPost } from '../api.js';
import ActionBar from '../components/ActionBar.jsx';
import BoardArea from '../components/BoardArea.jsx';
import { EvalText, useEval } from '../components/Eval.jsx';
import MoveList from '../components/MoveList.jsx';
import { advance, answer, continueAfterCorrection, retry, start } from '../lib/drillSession.js';
import { mistakeLine, mistakeReasons } from '../lib/mistakes.js';

const OPPONENT_DELAY_MS = 400;
const CORRECTION_COLOR = '#e05252';

function sessionFor(item) {
  const { fen, before, line } = mistakeLine(item);
  return { before, state: start(line, { auto: false, fen }) };
}

export default function MistakesDrill() {
  const { id } = useParams();
  const [items, setItems] = useState([]);
  const [pos, setPos] = useState(0);
  const [session, setSession] = useState(null);
  const [before, setBefore] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [color, setColor] = useState('w');
  const [reveal, setReveal] = useState(false);
  const requestId = useRef(0);

  const show = useCallback((list, i) => {
    setPos(i);
    if (i >= list.length) {
      setSession(null);
      return;
    }
    const s = sessionFor(list[i]);
    setBefore(s.before);
    setSession(s.state);
  }, []);

  const load = useCallback(async () => {
    const rid = ++requestId.current;
    setLoading(true);
    setError('');
    setSession(null);
    try {
      const [list, res] = await Promise.all([apiGet('/api/repertoires'), apiGet(`/api/repertoires/${id}/mistakes`)]);
      if (rid !== requestId.current) return;
      const rep = (Array.isArray(list) ? list : []).find((r) => String(r.id) === String(id));
      setColor(rep ? rep.color : 'w');
      const next = (res && res.items) || [];
      setItems(next);
      show(next, 0);
    } catch (err) {
      if (rid === requestId.current) setError(err.message);
    } finally {
      if (rid === requestId.current) setLoading(false);
    }
  }, [id, show]);

  useEffect(() => { load(); }, [load]);

  const status = session && session.status;
  const index = session && session.index;
  useEffect(() => {
    if (status !== 'opponent') return undefined;
    const t = setTimeout(() => setSession((s) => s && advance(s)), OPPONENT_DELAY_MS);
    return () => clearTimeout(t);
  }, [status, index]);

  useEffect(() => { setReveal(false); }, [status, index, pos]);

  const item = items[pos];

  function onMove(uci) {
    if (!session || session.status !== 'awaiting') return false;
    const { state, result } = answer(session, uci, { auto: false });
    if (!result) return false;
    setSession(state);
    if (!result.retry) {
      apiPost(`/api/repertoires/${id}/mistakes/answer`, { epd: item.epd, uci: item.answerUci, correct: result.correct })
        .catch((err) => setError(err.message));
    }
    return result.correct;
  }

  const ev = useEval(session ? session.fen : null);
  const showing = !!session && session.status === 'showing';
  const done = !!session && session.status === 'done';
  const finished = !loading && !error && !session;
  const arrows = reveal && session && session.correction
    ? [{ from: session.correction.from, to: session.correction.to, color: CORRECTION_COLOR }]
    : [];

  return (
    <div className="page">
      <h1>Mistakes drill</h1>
      {loading && <p className="muted">Loading…</p>}
      {error && <p className="error" role="alert">{error}</p>}
      {finished && (
        <div className="card stack">
          <p className="muted">
            {items.length === 0
              ? 'No mistakes to drill. Play and analyse games, or train this repertoire, to find some.'
              : `You went through all ${items.length} positions.`}
          </p>
          <div className="row">
            {items.length > 0 && <button type="button" className="btn btn--primary" onClick={load}>Go again</button>}
            <Link to={`/repertoires/${id}/drill`}>Normal drill</Link>
          </div>
        </div>
      )}
      {session && item && (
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
            <p className="muted">Position {pos + 1} of {items.length}</p>
            <EvalText ev={ev} />
            <MoveList sans={[...before, ...session.line.slice(0, session.index).map((n) => n.san)]} emptyText="The position is the initial one." />
            {session.status === 'awaiting' && <p className="drill-status slot-status">{session.retryIndex === session.index ? 'Try again' : 'Your move'}</p>}
            {session.status === 'opponent' && <p className="drill-status muted slot-status">Replaying the moves…</p>}
            {showing && (
              <p className="drill-status drill-status--wrong slot-status">
                {reveal ? `The arrow shows ${item.answerSan}.` : 'Not the move.'}
              </p>
            )}
            {done && <p className="drill-status drill-status--done slot-status">{item.answerSan} is right</p>}
            <ul className="muted mistake-reasons">
              {mistakeReasons(item).map((r) => <li key={r}>{r}</li>)}
            </ul>
            <ActionBar
              actions={[
                { icon: 'retry', label: 'Retry', primary: true, hidden: !showing, onClick: () => setSession((s) => retry(s)) },
                { icon: 'eye', label: 'Show answer', hidden: !showing || reveal, onClick: () => setReveal(true) },
                { icon: 'forward', label: 'Continue', hidden: !showing, onClick: () => setSession((s) => continueAfterCorrection(s, { auto: false })) },
                { icon: 'next', label: 'Next', primary: true, hidden: !done, onClick: () => show(items, pos + 1) },
              ]}
            />
          </div>
        </div>
      )}
    </div>
  );
}
