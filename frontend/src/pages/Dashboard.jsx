import { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import GameFilters from '../components/GameFilters.jsx';
import Histogram from '../components/Histogram.jsx';
import ViewState from '../components/ViewState.jsx';
import { qs } from '../lib/query.js';
import { asItems, useApi } from '../lib/useApi.js';

const pct = (n) => `${Number(n).toFixed(0)}%`;
const sideName = (c) => (c === 'w' ? 'White' : 'Black');
// An opening is a (colour, family) pair: the same family as White and as Black are different openings.
const openingKey = (o) => `${o.color}|${o.family}`;
const openingLabel = (o) => `${o.family} as ${sideName(o.color)}`;

export default function Dashboard() {
  const [color, setColor] = useState('');
  const [timeClass, setTimeClass] = useState('');
  const [group, setGroup] = useState('family');
  const [pick, setPick] = useState('');  // openingKey of the opening shown in blunder timing
  const [relativeTo, setRelativeTo] = useState('book');

  const filter = qs({ color, timeClass });
  const summary = useApi(`/api/insights/summary${filter}`);
  const openings = useApi(`/api/insights/openings${qs({ color, timeClass, group })}`);
  const tactics = useApi(`/api/insights/tactics${filter}`);
  const openingRows = asItems(openings.data);
  const pickOptions = [...new Map(openingRows.map((o) => [openingKey(o), o])).values()];
  const picked = pickOptions.find((o) => openingKey(o) === pick);
  const timing = useApi(
    picked
      ? `/api/insights/blunder-timing${qs({ color: color || picked.color, timeClass, family: picked.family, relativeTo })}`
      : null,
  );
  const cov = summary.data && summary.data.coverage;

  // Default the timing opening to the worst one; keep a pick only while it is still listed.
  useEffect(() => {
    if (pickOptions.length === 0) return;
    if (!picked) setPick(openingKey(pickOptions[0]));
  }, [pickOptions, picked]);

  const noGames = cov && cov.analyzed === 0;

  return (
    <div className="page">
      <h1>Dashboard</h1>

      <div className="card filter-bar">
        <GameFilters color={color} timeClass={timeClass} onColor={setColor} onTimeClass={setTimeClass} />
        {cov && (
          <p className="muted filter-bar__coverage">
            Based on <span className="num">{cov.analyzed}</span> of <span className="num">{cov.total}</span> games from the last 12 months
          </p>
        )}
      </div>

      {noGames ? (
        <div className="card">
          <p className="muted">No analysed games yet. Import and analyse your games on the <Link to="/setup">Setup</Link> page.</p>
        </div>
      ) : (
        <>
          <section className="card stack">
            <h2>What to train</h2>
            <ViewState loading={summary.loading} error={summary.error} empty={asItems(summary.data).length === 0} emptyText="Nothing to flag yet. Analyse more games.">
              <ul className="train-list">
                {asItems(summary.data).map((s, i) => (
                  <li key={i}>
                    <span className="train-list__type">{s.type}</span> {s.label}
                    <span className="muted"> · <span className="num">{s.count}</span> games or errors</span>
                  </li>
                ))}
              </ul>
            </ViewState>
          </section>

          <section className="card stack">
            <div className="row">
              <h2>Openings</h2>
              <div className="toggle">
                {['family', 'variation'].map((g) => (
                  <button key={g} type="button" className={`btn btn--secondary${group === g ? ' is-active' : ''}`} onClick={() => setGroup(g)}>
                    {g === 'family' ? 'Family' : 'Variation'}
                  </button>
                ))}
              </div>
            </div>
            <ViewState loading={openings.loading} error={openings.error} empty={openingRows.length === 0} emptyText="No opening has enough games yet (5 needed).">
              <table className="table">
                <thead>
                  <tr><th>Opening</th><th className="num">Games</th><th className="num">W</th><th className="num">D</th><th className="num">L</th><th className="num">Score</th></tr>
                </thead>
                <tbody>
                  {openingRows.map((o) => (
                    <tr key={`${o.color}|${o.family}|${o.variation}`}>
                      <td>{o.family}{group === 'variation' && o.variation ? `: ${o.variation}` : ''} as {sideName(o.color)}</td>
                      <td className="num">{o.games}</td>
                      <td className="num">{o.wins}</td>
                      <td className="num">{o.draws}</td>
                      <td className="num">{o.losses}</td>
                      <td className="num">{pct(o.scorePct)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </ViewState>
          </section>

          <section className="card stack">
            <div className="row">
              <h2>Where your first mistakes come</h2>
              <select className="input" aria-label="Opening" value={pick} onChange={(e) => setPick(e.target.value)}>
                {pickOptions.map((o) => <option key={openingKey(o)} value={openingKey(o)}>{openingLabel(o)}</option>)}
              </select>
              <div className="toggle">
                {[['book', 'After book'], ['repertoire', 'After repertoire']].map(([v, t]) => (
                  <button key={v} type="button" className={`btn btn--secondary${relativeTo === v ? ' is-active' : ''}`} onClick={() => setRelativeTo(v)}>{t}</button>
                ))}
              </div>
            </div>
            <ViewState loading={timing.loading} error={timing.error} empty={!picked || asItems(timing.data).length === 0} emptyText="No timing data for this opening yet.">
              <p className="muted">Moves after leaving {relativeTo === 'book' ? 'book' : 'your repertoire'} when the first error happened.</p>
              <h3 className="sub">First mistakes</h3>
              <Histogram items={asItems(timing.data)} valueKey="firstMistakes" label="First mistakes by moves after exit" />
              <h3 className="sub">First blunders</h3>
              <Histogram items={asItems(timing.data)} valueKey="firstBlunders" label="First blunders by moves after exit" />
            </ViewState>
          </section>

          <section className="card stack">
            <h2>Tactics</h2>
            <ViewState loading={tactics.loading} error={tactics.error} empty={asItems(tactics.data).length === 0} emptyText="No tactical patterns found yet.">
              <table className="table">
                <thead>
                  <tr><th>Kind</th><th>Motif</th><th className="num">Count</th><th className="num">Avg drop</th></tr>
                </thead>
                <tbody>
                  {asItems(tactics.data).map((t) => (
                    <tr key={`${t.kind}|${t.motif}|${t.sub}`}>
                      <td>{t.kind}</td>
                      <td>
                        {t.kind === 'missed' ? (
                          <Link to={`/puzzles?motif=${encodeURIComponent(t.motif)}`}>{t.motif}{t.sub ? ` (${t.sub})` : ''}</Link>
                        ) : (
                          `${t.motif}${t.sub ? ` (${t.sub})` : ''}`
                        )}
                      </td>
                      <td className="num">{t.count}</td>
                      <td className="num">{Number(t.avgDrop).toFixed(0)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </ViewState>
          </section>
        </>
      )}
    </div>
  );
}
