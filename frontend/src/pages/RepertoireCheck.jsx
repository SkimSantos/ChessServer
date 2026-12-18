import { Link, useParams } from 'react-router-dom';
import ViewState from '../components/ViewState.jsx';
import { formatDate } from '../lib/format.js';
import { useApi } from '../lib/useApi.js';

const WHO = {
  user_deviated: 'You',
  opponent_new_move: 'Opponent',
  end_of_repertoire: 'Repertoire ended',
};

export function summarySentence(s) {
  if (!s) return '';
  const parts = [`You left your repertoire first in ${s.userDeviations} games; opponents went off-book in ${s.opponentNew}.`];
  if (s.mostCommon) {
    parts.push(`Most common exit: move ${Math.ceil(s.mostCommon.ply / 2)} in the ${s.mostCommon.family} (${s.mostCommon.count} games).`);
  }
  return parts.join(' ');
}

export default function RepertoireCheck() {
  const { id } = useParams();
  const { data, loading, error } = useApi(`/api/repertoires/${id}/check`);
  const games = (data && data.games) || [];

  return (
    <div className="page">
      <h1>Check against games</h1>
      <div className="card stack">
        <ViewState loading={loading} error={error} empty={!!data && games.length === 0} emptyText="No analysed games leave this repertoire yet. Import and analyse more games.">
          {data && (
            <>
              <p className="check-summary">{summarySentence(data.summary)}</p>
              <table className="table">
                <thead>
                  <tr><th>Game</th><th className="num">Move</th><th>Who</th><th>Played</th><th>Expected</th></tr>
                </thead>
                <tbody>
                  {games.map((g) => (
                    <tr key={g.gameId}>
                      <td><Link to={`/games/${g.gameId}`}>{formatDate(g.endTime) || `Game ${g.gameId}`}</Link></td>
                      <td className="num">{Math.ceil(g.ply / 2)}</td>
                      <td>{WHO[g.kind] || g.kind}</td>
                      <td>{g.played}</td>
                      <td>{g.expectedSan || '—'}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </>
          )}
        </ViewState>
      </div>
      <Link to="/repertoires">Back to repertoires</Link>
    </div>
  );
}
