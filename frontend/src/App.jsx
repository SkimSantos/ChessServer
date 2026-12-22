import { useCallback, useEffect, useState } from 'react';
import { Navigate, Outlet, Route, Routes, useLocation, useNavigate } from 'react-router-dom';
import { ApiError, apiGet, apiPost, setUnauthorizedHandler } from './api.js';
import NavBar from './components/NavBar.jsx';
import Login from './pages/Login.jsx';
import Setup from './pages/Setup.jsx';
import Dashboard from './pages/Dashboard.jsx';
import Games from './pages/Games.jsx';
import GameView from './pages/GameView.jsx';
import Puzzles from './pages/Puzzles.jsx';
import Repertoires from './pages/Repertoires.jsx';
import RepertoireEditor from './pages/RepertoireEditor.jsx';
import Drill from './pages/Drill.jsx';
import MistakesDrill from './pages/MistakesDrill.jsx';
import Stats from './pages/Stats.jsx';
import RepertoireCheck from './pages/RepertoireCheck.jsx';

export default function App() {
  const navigate = useNavigate();
  const location = useLocation();
  // auth: null = unknown, false = logged out, true = logged in
  const [auth, setAuth] = useState(null);
  const [username, setUsername] = useState(null);
  const [error, setError] = useState('');

  const load = useCallback(async () => {
    try {
      const s = await apiGet('/api/session');
      if (!s.authenticated) {
        setAuth(false);
        return;
      }
      const settings = await apiGet('/api/settings');
      setUsername(settings.username);
      setAuth(true);
      setError('');
      // Fetch new chess.com games in the background; the server skips it if it synced recently.
      if (settings.username) apiPost('/api/import/sync').catch(() => {});
    } catch (err) {
      if (err instanceof ApiError && err.status === 401) setAuth(false);
      else setError(err.message);
    }
  }, []);

  useEffect(() => {
    setUnauthorizedHandler(() => setAuth(false));
    load();
  }, [load]);

  async function logout() {
    try {
      await apiPost('/api/logout');
    } catch {
      // Session cleanup below happens regardless; a failed call just leaves a stale cookie.
    } finally {
      setAuth(false);
      setUsername(null);
      navigate('/login');
    }
  }

  if (error) return <main className="login"><p className="error" role="alert">{error}</p></main>;
  if (auth === null) return <main className="login"><p className="muted">Loading…</p></main>;

  if (!auth) {
    return (
      <Routes>
        <Route path="/login" element={<Login onLoggedIn={async () => { await load(); navigate('/'); }} />} />
        <Route path="*" element={<Navigate to="/login" replace />} />
      </Routes>
    );
  }

  const needsSetup = !username;
  return (
    <Routes>
      <Route path="/login" element={<Navigate to="/" replace />} />
      <Route
        element={
          <>
            <NavBar onLogout={logout} />
            <div className="container">
              {needsSetup && location.pathname !== '/setup' ? <Navigate to="/setup" replace /> : <Outlet />}
            </div>
          </>
        }
      >
        <Route path="/setup" element={<Setup username={username} onUsernameSaved={setUsername} />} />
        <Route path="/" element={<Dashboard />} />
        <Route path="/games" element={<Games />} />
        <Route path="/games/:id" element={<GameView />} />
        <Route path="/puzzles" element={<Puzzles />} />
        <Route path="/stats" element={<Stats />} />
        <Route path="/repertoires" element={<Repertoires />} />
        <Route path="/repertoires/:id" element={<RepertoireEditor />} />
        <Route path="/repertoires/:id/drill" element={<Drill />} />
        <Route path="/repertoires/:id/mistakes" element={<MistakesDrill />} />
        <Route path="/repertoires/:id/check" element={<RepertoireCheck />} />
        <Route path="*" element={<Navigate to="/" replace />} />
      </Route>
    </Routes>
  );
}
