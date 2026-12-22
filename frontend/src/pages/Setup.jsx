import { useEffect, useState } from 'react';
import { apiGet, apiPost, apiPut } from '../api.js';
import { formatDateTime } from '../lib/format.js';

const POLL_MS = 3000;

function StatusPanel({ status }) {
  if (!status) return <p className="muted">Loading…</p>;
  const { state, message, monthsDone, monthsTotal, games, lastSync } = status;
  return (
    <div className="import-status">
      <p>
        State: <strong>{state}</strong>
      </p>
      <p className="num">
        Months: {monthsDone} / {monthsTotal}
      </p>
      <p className="num">
        Games analyzed: {games.analyzed} / {games.total}
        {games.pending > 0 && ` (${games.pending} pending)`}
        {games.failed > 0 && ` (${games.failed} failed)`}
      </p>
      <p className="muted">
        Last synced: {lastSync ? formatDateTime(lastSync) : 'never'}. New games are fetched when you open the site and every 6 hours.
      </p>
      {state === 'error' && <p className="error" role="alert">{message}</p>}
      {state === 'idle' && games.total === 0 && (
        <p className="muted">No games yet. Set your username and start an import.</p>
      )}
    </div>
  );
}

export default function Setup({ username, onUsernameSaved }) {
  const [name, setName] = useState(username || '');
  const [saveError, setSaveError] = useState('');
  const [saving, setSaving] = useState(false);
  const [status, setStatus] = useState(null);
  const [statusError, setStatusError] = useState('');
  const [importError, setImportError] = useState('');

  useEffect(() => {
    let cancelled = false;
    async function poll() {
      try {
        const s = await apiGet('/api/import/status');
        if (!cancelled) {
          setStatus(s);
          setStatusError('');
        }
      } catch (err) {
        if (!cancelled) setStatusError(err.message);
      }
    }
    poll();
    const id = setInterval(poll, POLL_MS);
    return () => {
      cancelled = true;
      clearInterval(id);
    };
  }, []);

  async function save(e) {
    e.preventDefault();
    setSaving(true);
    setSaveError('');
    try {
      const res = await apiPut('/api/settings', { username: name });
      setName(res.username);
      onUsernameSaved(res.username);
    } catch (err) {
      setSaveError(err.message);
    } finally {
      setSaving(false);
    }
  }

  async function startImport() {
    setImportError('');
    try {
      await apiPost('/api/import');
      setStatus(await apiGet('/api/import/status'));
    } catch (err) {
      setImportError(err.message);
    }
  }

  const running = status?.state === 'running';

  return (
    <div className="page">
      <h1>Setup</h1>
      <form className="card stack" onSubmit={save}>
        <h2>chess.com username</h2>
        <label className="field">
          <span className="field__label">Username</span>
          <input className="input" value={name} onChange={(e) => setName(e.target.value)} />
        </label>
        {saveError && <p className="error" role="alert">{saveError}</p>}
        <div>
          <button className="btn btn--primary" type="submit" disabled={saving || !name.trim()}>
            {saving ? 'Saving…' : 'Save'}
          </button>
        </div>
      </form>

      <section className="card stack">
        <h2>Import games</h2>
        <p className="muted">Fetches your games from the last 12 months and analyzes them.</p>
        <div>
          <button className="btn btn--primary" onClick={startImport} disabled={!username || running}>
            {running ? 'Importing…' : 'Import games'}
          </button>
        </div>
        {!username && <p className="muted">Save a username first.</p>}
        {importError && <p className="error" role="alert">{importError}</p>}
        {statusError && <p className="error" role="alert">{statusError}</p>}
        <StatusPanel status={status} />
      </section>
    </div>
  );
}
