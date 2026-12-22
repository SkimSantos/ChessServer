import { useState } from 'react';
import { Link } from 'react-router-dom';
import ViewState from '../components/ViewState.jsx';
import { DEFAULT_WINDOW, WINDOWS, pct, tallySegments } from '../lib/stats.js';
import { useApi } from '../lib/useApi.js';

const PHASES = { opening: 'Opening', middlegame: 'Middlegame', endgame: 'Endgame' };

function TallyBar({ tally }) {
  const segs = tallySegments(tally);
  if (segs.length === 0) return <div className="tally-bar tally-bar--empty" />;
  return (
    <div className="tally-bar" role="img" aria-label={`${tally.correct} correct, ${tally.wrong} wrong`}>
      {segs.map((s) => <span key={s.key} className={`tally-bar__seg tally-bar__seg--${s.key}`} style={{ width: `${s.pct}%` }} />)}
    </div>
  );
}

function TallyCard({ title, tally, inaccuracies = false, emptyText }) {
  const t = tally || { moves: 0, correct: 0, inaccuracies: 0, wrong: 0 };
  return (
    <section className="card stack stat-card">
      <h3 className="sub">{title}</h3>
      {t.moves === 0 ? (
        <p className="muted">{emptyText}</p>
      ) : (
        <>
          <p className="stat-big num">{pct(t.correct, t.moves)}% <span className="muted">correct</span></p>
          <TallyBar tally={t} />
          <p className="muted num">
            {t.correct} correct{inaccuracies ? ` · ${t.inaccuracies} inaccuracies` : ''} · {t.wrong} wrong · last {t.moves} moves
          </p>
        </>
      )}
    </section>
  );
}

export default function Stats() {
  const [last, setLast] = useState(DEFAULT_WINDOW);
  const { data, loading, error } = useApi(`/api/stats?last=${last}`);
  const games = data && data.games;
  const training = data && data.training;

  return (
    <div className="page">
      <h1>Stats</h1>
      <div className="segmented" role="group" aria-label="Moves counted">
        {WINDOWS.map((w) => (
          <button key={w} type="button" className={`segmented__btn${w === last ? ' segmented__btn--on' : ''}`} aria-pressed={w === last} onClick={() => setLast(w)}>
            Last {w}
          </button>
        ))}
      </div>
      <ViewState loading={loading && !data} error={error} empty={false}>
        {data && (
          <>
            <h2>chess.com games</h2>
            <TallyCard title="Your moves" tally={games.total} inaccuracies emptyText="No analysed games yet." />
            {games.total.moves > 0 && (
              <section className="card stack">
                <h3 className="sub">Errors by phase</h3>
                <table className="table">
                  <thead><tr><th>Phase</th><th className="num">Moves</th><th className="num">Wrong</th><th className="num hide-sm">Inaccuracies</th><th className="num">Wrong %</th></tr></thead>
                  <tbody>
                    {games.phases.map((p) => (
                      <tr key={p.phase}>
                        <td>{PHASES[p.phase] || p.phase}</td>
                        <td className="num">{p.moves}</td>
                        <td className="num">{p.wrong}</td>
                        <td className="num hide-sm">{p.inaccuracies}</td>
                        <td className="num">{p.moves ? `${pct(p.wrong, p.moves)}%` : '–'}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </section>
            )}

            <h2>Training on this site</h2>
            <div className="stat-grid">
              <TallyCard title="Puzzles" tally={training.puzzle} emptyText="Solve puzzles to see stats." />
              <TallyCard title="Drill" tally={training.drill} emptyText="Drill a repertoire to see stats." />
              <TallyCard title="Mistakes drill" tally={training.mistakes} emptyText="Use the mistakes drill to see stats." />
            </div>
            <section className="card stack">
              <h3 className="sub">Puzzle errors by motif</h3>
              {training.motifs.length === 0 ? <p className="muted">No puzzle errors in this window.</p> : (
                <table className="table">
                  <thead><tr><th>Motif</th><th className="num">Wrong</th><th className="num">Moves</th></tr></thead>
                  <tbody>
                    {training.motifs.map((m) => (
                      <tr key={m.label}>
                        <td>{m.label === 'other' ? 'Other' : <Link to={`/puzzles?motif=${encodeURIComponent(m.label)}`}>{m.label}</Link>}</td>
                        <td className="num">{m.wrong}</td>
                        <td className="num">{m.moves}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              )}
            </section>
            <section className="card stack">
              <h3 className="sub">Opening errors by line</h3>
              {training.lines.length === 0 ? <p className="muted">No drill errors in this window.</p> : (
                <table className="table">
                  <thead><tr><th>Line</th><th className="num">Wrong</th><th className="num">Moves</th></tr></thead>
                  <tbody>
                    {training.lines.map((l) => (
                      <tr key={`${l.repertoireId}|${l.label}`}>
                        <td>
                          {l.repertoireId ? <Link to={`/repertoires/${l.repertoireId}/mistakes`}>{l.label}</Link> : l.label}
                          {l.repertoire && <span className="muted"> · {l.repertoire}</span>}
                        </td>
                        <td className="num">{l.wrong}</td>
                        <td className="num">{l.moves}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              )}
            </section>
          </>
        )}
      </ViewState>
    </div>
  );
}
