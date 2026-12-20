import { useCallback, useEffect, useRef, useState } from 'react';
import { Link } from 'react-router-dom';
import { apiDelete, apiGet, apiPost } from '../api.js';
import ViewState from '../components/ViewState.jsx';
import { asItems } from '../lib/useApi.js';

export default function Repertoires() {
  const [items, setItems] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [actionError, setActionError] = useState('');
  const [name, setName] = useState('');
  const [color, setColor] = useState('w');
  const [genMode, setGenMode] = useState('color');
  const [genThreshold, setGenThreshold] = useState('mistake');
  const [generating, setGenerating] = useState(false);
  const [genResult, setGenResult] = useState('');
  const requestId = useRef(0);

  const load = useCallback(async () => {
    const id = ++requestId.current;
    try {
      const d = await apiGet('/api/repertoires');
      if (id !== requestId.current) return;
      setItems(asItems(d));
      setError('');
    } catch (err) {
      if (id === requestId.current) setError(err.message);
    } finally {
      if (id === requestId.current) setLoading(false);
    }
  }, []);

  useEffect(() => { load(); }, [load]);

  async function create(e) {
    e.preventDefault();
    if (!name.trim()) return;
    try {
      setActionError('');
      await apiPost('/api/repertoires', { name: name.trim(), color });
      setName('');
      await load();
    } catch (err) {
      setActionError(err.message);
    }
  }

  async function generate(e) {
    e.preventDefault();
    setGenerating(true);
    setGenResult('');
    try {
      setActionError('');
      const d = await apiPost('/api/repertoires/generate', { mode: genMode, threshold: genThreshold });
      const n = d.created.length;
      let msg = n === 0 ? 'Not enough analysed games to build a repertoire.' : `Created ${n} repertoire${n === 1 ? '' : 's'}.`;
      if (d.pendingGames > 0) msg += ` ${d.pendingGames} game${d.pendingGames === 1 ? ' is' : 's are'} still waiting for analysis.`;
      setGenResult(msg);
      await load();
    } catch (err) {
      setActionError(err.message);
    } finally {
      setGenerating(false);
    }
  }

  async function remove(r) {
    if (!window.confirm(`Delete repertoire "${r.name}" and all its moves?`)) return;
    try {
      setActionError('');
      await apiDelete(`/api/repertoires/${r.id}`);
      await load();
    } catch (err) {
      setActionError(err.message);
    }
  }

  return (
    <div className="page">
      <h1>Repertoires</h1>
      <form className="card rep-form" onSubmit={create}>
        <label className="field">
          <span className="field__label">Name</span>
          <input className="input" value={name} onChange={(e) => setName(e.target.value)} placeholder="Caro-Kann" />
        </label>
        <label className="field">
          <span className="field__label">Colour</span>
          <select className="input" value={color} onChange={(e) => setColor(e.target.value)}>
            <option value="w">White</option>
            <option value="b">Black</option>
          </select>
        </label>
        <button type="submit" className="btn btn--primary" disabled={!name.trim()}>Create</button>
      </form>
      <form className="card rep-form" onSubmit={generate}>
        <label className="field">
          <span className="field__label">Generate from my games</span>
          <select className="input" value={genMode} onChange={(e) => setGenMode(e.target.value)}>
            <option value="color">One per colour</option>
            <option value="family">One per opening</option>
          </select>
        </label>
        <label className="field">
          <span className="field__label">Fix moves graded</span>
          <select className="input" value={genThreshold} onChange={(e) => setGenThreshold(e.target.value)}>
            <option value="mistake">Mistake or worse</option>
            <option value="inaccuracy">Inaccuracy or worse</option>
          </select>
        </label>
        <button type="submit" className="btn btn--primary" disabled={generating}>{generating ? 'Generating…' : 'Generate'}</button>
        {genResult && <p className="muted rep-gen__result" role="status">{genResult}</p>}
      </form>
      {actionError && <p className="error" role="alert">{actionError}</p>}
      <div className="card stack">
        <ViewState loading={loading} error={error} empty={items.length === 0} emptyText="No repertoires yet. Create one above, then add your moves on the board.">
          <ul className="rep-list">
            {items.map((r) => (
              <li key={r.id} className="rep-list__item">
                <span className="rep-list__name">{r.name}{r.generated && <span className="rep-tag">auto</span>}</span>
                <span className="muted">{r.color === 'b' ? 'Black' : 'White'}</span>
                <span className="rep-list__actions">
                  <Link className="btn btn--secondary" to={`/repertoires/${r.id}`}>Edit</Link>
                  <Link className="btn btn--secondary" to={`/repertoires/${r.id}/drill`}>Drill</Link>
                  <Link className="btn btn--secondary" to={`/repertoires/${r.id}/mistakes`}>Mistakes</Link>
                  <Link className="btn btn--secondary" to={`/repertoires/${r.id}/check`}>Check games</Link>
                  <button type="button" className="btn btn--danger" onClick={() => remove(r)}>Delete</button>
                </span>
              </li>
            ))}
          </ul>
        </ViewState>
      </div>
    </div>
  );
}
