import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Link, useSearchParams } from 'react-router-dom';
import { apiGet, apiPost } from '../api.js';
import { Chess } from 'chess.js';
import ActionBar from '../components/ActionBar.jsx';
import BoardArea from '../components/BoardArea.jsx';
import { EvalText, useEval } from '../components/Eval.jsx';
import MoveList from '../components/MoveList.jsx';
import { applyAutoReply, canRetry, giveUp, retry, solutionArrows, start, userMove } from '../lib/puzzleSession.js';
import { fromUci } from '../lib/uci.js';

const MOTIFS = ['mate', 'fork', 'pin', 'skewer', 'discovered', 'hanging', 'other'];
const REPLY_DELAY_MS = 400;

export default function Puzzles() {
  const [params, setParams] = useSearchParams();
  const motif = params.get('motif') || '';
  const [puzzle, setPuzzle] = useState(null);
  const [session, setSession] = useState(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [reveal, setReveal] = useState(false);
  const [gameSans, setGameSans] = useState([]);
  const recorded = useRef(false);
  const requestId = useRef(0);

  const load = useCallback(async () => {
    const id = ++requestId.current;
    setLoading(true);
    setError('');
    setReveal(false);
    setPuzzle(null);
    setSession(null);
    try {
      const p = await apiGet(`/api/puzzles${motif ? `?motif=${encodeURIComponent(motif)}` : ''}`);
      if (id !== requestId.current) return;
      recorded.current = false;
      setPuzzle(p);
      setSession(p ? start(p) : null);
      setGameSans([]);
      if (p) {
        // The game's moves before the puzzle; the panel works without them if this fails.
        apiGet(`/api/games/${p.gameId}`)
          .then((g) => {
            if (id !== requestId.current) return;
            const moves = (g && g.moves) || [];
            setGameSans(moves.filter((m) => m.ply < p.ply).sort((a, b) => a.ply - b.ply).map((m) => m.san));
          })
          .catch(() => {});
      }
    } catch (err) {
      if (id !== requestId.current) return;
      setError(err.message);
    } finally {
      if (id === requestId.current) setLoading(false);
    }
  }, [motif]);

  useEffect(() => { load(); }, [load]);

  // Opponent reply after a short delay.
  const pendingReply = session && session.autoReply;
  useEffect(() => {
    if (!pendingReply) return undefined;
    const t = setTimeout(() => setSession((s) => s && applyAutoReply(s)), REPLY_DELAY_MS);
    return () => clearTimeout(t);
  }, [pendingReply, session && session.index]);

  // Exactly one attempt per puzzle, on the first solved/failed transition.
  const status = session && session.status;
  useEffect(() => {
    if (!puzzle || recorded.current || (status !== 'solved' && status !== 'failed')) return;
    recorded.current = true;
    apiPost(`/api/puzzles/${puzzle.gameId}/${puzzle.ply}/attempt`, {
      solved: status === 'solved',
      correctMoves: Math.ceil(session.index / 2),  // user moves played (odd index: reply pending); ignored when solved
    })
      .catch((err) => setError(err.message));
  }, [status, puzzle]);

  function onMove(uci) {
    if (!session || session.status !== 'playing' || session.autoReply) return false;
    const next = userMove(session, uci);
    setSession(next);
    return next.status !== 'failed';
  }

  function setMotif(value) {
    setParams(value ? { motif: value } : {});
  }

  // SAN of the solution moves played so far.
  const solutionSans = useMemo(() => {
    if (!puzzle || !session) return [];
    const chess = new Chess(puzzle.fen);
    const sans = [];
    try {
      for (let i = 0; i < session.index; i += 1) sans.push(chess.move(fromUci(session.solution[i])).san);
    } catch {
      // stop at an unplayable move
    }
    return sans;
  }, [puzzle, session]);

  const ev = useEval(session ? session.fen : null);

  const arrows = useMemo(() => (reveal && session ? solutionArrows(session) : []), [reveal, session]);
  const orientation = puzzle && puzzle.fen.split(' ')[1] === 'b' ? 'black' : 'white';
  const interactive = !!session && session.status === 'playing' && !session.autoReply;

  return (
    <div className="page">
      <h1>Puzzles</h1>
      <label className="puzzle-panel__filter">
        <span className="muted">Motif</span>
        <select value={motif} onChange={(e) => setMotif(e.target.value)}>
          <option value="">All motifs</option>
          {MOTIFS.map((m) => <option key={m} value={m}>{m}</option>)}
        </select>
      </label>
      {loading && <p className="muted">Loading…</p>}
      {error && <p className="error" role="alert">{error}</p>}
      {!loading && !error && !puzzle && (
        <div className="card stack">
          <p className="muted">{motif ? 'No puzzles yet for this motif — analyse more games.' : 'No puzzles yet — analyse more games.'}</p>
          <Link to="/">Back to the dashboard</Link>
        </div>
      )}
      {!loading && puzzle && session && (
        <div className="layout-board">
          <BoardArea ev={ev} fen={session.fen} orientation={orientation} interactive={interactive} arrows={arrows} onMove={onMove} />
          <div className="card stack board-side">
            <p className="puzzle-panel__meta muted">
              Find the best move for {orientation}. Motif: {puzzle.motif}{puzzle.sub ? ` (${puzzle.sub})` : ''}
            </p>
            {session.status === 'playing' && <p className="puzzle-panel__status slot-status">Your move</p>}
            {session.status === 'solved' && (
              <p className="puzzle-panel__status puzzle-panel__status--solved slot-status">{session.retried ? 'Solved on retry' : 'Solved'}</p>
            )}
            {session.status === 'failed' && <p className="puzzle-panel__status puzzle-panel__status--failed slot-status">Not quite</p>}
            <EvalText ev={ev} />
            <MoveList
              sans={[...gameSans, ...solutionSans]}
              firstPly={puzzle.ply - gameSans.length}
              highlightFrom={gameSans.length}
              emptyText="Loading the game moves…"
            />
            <ActionBar
              actions={[
                { icon: 'retry', label: 'Retry', primary: true, hidden: !canRetry(session), onClick: () => setSession((s) => retry(s)) },
                { icon: 'bulb', label: 'Solution', disabled: reveal || session.status === 'solved', onClick: () => { setReveal(true); setSession((s) => giveUp(s)); } },
                { icon: 'next', label: 'Next', primary: session.status !== 'playing' && !canRetry(session), onClick: load },
              ]}
            />
          </div>
        </div>
      )}
    </div>
  );
}
