import { useState } from 'react';
import { Link } from 'react-router-dom';
import GameFilters from '../components/GameFilters.jsx';
import ViewState from '../components/ViewState.jsx';
import { formatDate, resultLabel } from '../lib/format.js';
import { qs } from '../lib/query.js';
import { asItems, useApi } from '../lib/useApi.js';

const PAGE = 25;

export default function Games() {
  const [offset, setOffset] = useState(0);
  const [color, setColor] = useState('');
  const [timeClass, setTimeClass] = useState('');
  const { data, loading, error } = useApi(`/api/games${qs({ limit: PAGE, offset, color, timeClass })}`);
  const items = asItems(data);
  const total = (data && data.total) || 0;

  return (
    <div className="page">
      <h1>Games</h1>
      <div className="card filter-bar">
        <GameFilters
          color={color}
          timeClass={timeClass}
          onColor={(v) => { setColor(v); setOffset(0); }}
          onTimeClass={(v) => { setTimeClass(v); setOffset(0); }}
        />
      </div>
      <div className="card stack">
        <ViewState loading={loading} error={error} empty={items.length === 0} emptyText={color || timeClass ? 'No games match these filters.' : 'No games yet. Import them on the Setup page.'}>
          <table className="table">
            <thead>
              <tr><th>Date</th><th>Players</th><th>Result</th><th className="hide-sm">Opening</th><th className="hide-sm">Status</th></tr>
            </thead>
            <tbody>
              {items.map((g) => (
                <tr key={g.id}>
                  <td className="num">{formatDate(g.endTime)}</td>
                  <td><Link to={`/games/${g.id}`}>{g.white} vs {g.black}</Link></td>
                  <td>{resultLabel(g.result)}</td>
                  <td className="hide-sm">{g.family}{g.variation ? `: ${g.variation}` : ''}</td>
                  <td className="hide-sm">{g.status}</td>
                </tr>
              ))}
            </tbody>
          </table>
          <div className="row">
            <button type="button" className="btn btn--secondary" disabled={offset === 0} onClick={() => setOffset(Math.max(0, offset - PAGE))}>Previous</button>
            <span className="muted num">{offset + 1}–{Math.min(offset + PAGE, total)} of {total}</span>
            <button type="button" className="btn btn--secondary" disabled={offset + PAGE >= total} onClick={() => setOffset(offset + PAGE)}>Next</button>
          </div>
        </ViewState>
      </div>
    </div>
  );
}
