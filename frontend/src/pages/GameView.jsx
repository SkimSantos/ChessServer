import { useEffect, useMemo, useState } from 'react';
import { useParams } from 'react-router-dom';
import ActionBar from '../components/ActionBar.jsx';
import BoardArea from '../components/BoardArea.jsx';
import EvalGraph from '../components/EvalGraph.jsx';
import ViewState from '../components/ViewState.jsx';
import { fromUci } from '../lib/uci.js';
import { fenAtPly, isBlackColor, stepPly } from '../lib/plyNav.js';
import { resultLabel } from '../lib/format.js';
import { useApi } from '../lib/useApi.js';

const GRADE_COLOR = { inaccuracy: 'var(--inaccuracy)', mistake: 'var(--mistake)', blunder: 'var(--blunder)' };

function moveLabel(i, san) {
  return i % 2 === 0 ? `${i / 2 + 1}. ${san}` : san;
}

export default function GameView() {
  const { id } = useParams();
  const { data: game, loading, error } = useApi(`/api/games/${id}`);
  const moves = useMemo(() => (game && game.moves) || [], [game]);
  const [ply, setPly] = useState(0);
  const [showBest, setShowBest] = useState(false);

  useEffect(() => { setPly(0); }, [id]);

  useEffect(() => {
    function onKey(e) {
      if (e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
      if (e.target && /^(INPUT|SELECT|TEXTAREA)$/.test(e.target.tagName)) return;
      const d = { ArrowLeft: -1, ArrowRight: 1, ArrowUp: -Infinity, ArrowDown: Infinity }[e.key];
      if (d === undefined) return;
      e.preventDefault();
      setPly((p) => (Number.isFinite(d) ? stepPly(p, d, moves.length) : d < 0 ? 0 : moves.length));
    }
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [moves.length]);

  const selected = ply > 0 ? moves[ply - 1] : null;
  const bestAvailable = selected && selected.bestUci && selected.bestUci !== selected.uci;
  const showingBest = showBest && bestAvailable;
  const fen = showingBest ? selected.fenBefore : fenAtPly(moves, ply);
  const arrows = showingBest ? [{ ...(({ from, to }) => ({ from, to }))(fromUci(selected.bestUci)), color: '#4f9d69' }] : [];

  return (
    <div className="page">
      <h1>Game</h1>
      <ViewState loading={loading} error={error} empty={!game} emptyText="Game not found.">
        {game && (
          <>
            <p className="muted">
              {game.white} vs {game.black} · {resultLabel(game.result)} · {game.family}{game.variation ? `: ${game.variation}` : ''}
              {game.url && <> · <a href={game.url} target="_blank" rel="noreferrer">chess.com</a></>}
            </p>
            {moves.length === 0 ? (
              <div className="card"><p className="muted">This game has not been analysed yet.</p></div>
            ) : (
              <div className="layout-board">
                <BoardArea fen={fen} orientation={isBlackColor(game.userColor) ? 'black' : 'white'} interactive={false} arrows={arrows} />
                <div className="card stack board-side">
                  <EvalGraph moves={moves} ply={ply} onSelect={setPly} />
                  <ActionBar
                    actions={[
                      { icon: 'first', label: 'Start', disabled: ply === 0, onClick: () => setPly(0) },
                      { icon: 'prev', label: 'Prev', disabled: ply === 0, onClick: () => setPly(stepPly(ply, -1, moves.length)) },
                      { icon: 'next', label: 'Next', disabled: ply === moves.length, onClick: () => setPly(stepPly(ply, 1, moves.length)) },
                      { icon: 'last', label: 'End', disabled: ply === moves.length, onClick: () => setPly(moves.length) },
                      { icon: 'star', label: showBest ? 'Hide best' : 'Best move', primary: showBest, disabled: !bestAvailable && !showBest, onClick: () => setShowBest(!showBest) },
                    ]}
                  />
                  {selected && selected.grade !== 'ok' && (
                    <p className="game-note slot-status" style={{ borderColor: GRADE_COLOR[selected.grade] }}>
                      {selected.grade}{selected.tacticMotif ? ` · ${selected.tacticMotif}` : ''}
                      {selected.bestUci ? ` · best was ${selected.bestUci}` : ''}
                    </p>
                  )}
                  <ol className="board-panel__moves slot-moves">
                    {moves.map((m, i) => (
                      <li key={i}>
                        <button
                          type="button"
                          className={`move move--${m.grade || 'ok'}${ply === i + 1 ? ' move--current' : ''}`}
                          onClick={() => setPly(i + 1)}
                        >
                          {moveLabel(i, m.san)}
                        </button>
                        {m.tacticMotif && m.grade !== 'ok' && <span className="move__tactic muted">{m.tacticMotif}</span>}
                      </li>
                    ))}
                  </ol>
                </div>
              </div>
            )}
          </>
        )}
      </ViewState>
    </div>
  );
}
