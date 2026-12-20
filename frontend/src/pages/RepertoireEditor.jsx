import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { apiDelete, apiGet, apiPost } from '../api.js';
import ActionBar from '../components/ActionBar.jsx';
import BoardArea from '../components/BoardArea.jsx';
import { START_FEN } from '../lib/drillSession.js';
import { planMove } from '../lib/playMove.js';


function childrenMap(nodes) {
  const map = new Map();
  for (const n of nodes) {
    const key = n.parentId ?? null;
    if (!map.has(key)) map.set(key, []);
    map.get(key).push(n);
  }
  return map;
}

function TreeList({ map, parentId, depth, selectedId, onSelect }) {
  const kids = map.get(parentId) || [];
  return kids.map((n) => (
    <li key={n.id} className="rep-tree__item">
      <button
        type="button"
        className={`rep-tree__node${n.isMain ? ' rep-tree__node--main' : ''}${n.id === selectedId ? ' rep-tree__node--selected' : ''}`}
        style={{ paddingLeft: 8 + depth * 14 }}
        onClick={() => onSelect(n.id)}
      >
        {n.san}
        {n.drill && <span className="muted rep-tree__box"> box {n.drill.box}</span>}
      </button>
      <ul className="rep-tree__children">
        <TreeList map={map} parentId={n.id} depth={depth + 1} selectedId={selectedId} onSelect={onSelect} />
      </ul>
    </li>
  ));
}

export default function RepertoireEditor() {
  const { id } = useParams();
  const [tree, setTree] = useState(null);
  const [selectedId, setSelectedId] = useState(null);
  const [warning, setWarning] = useState('');
  const [error, setError] = useState('');
  const [loading, setLoading] = useState(true);
  const [pendingFen, setPendingFen] = useState(null);
  const [boardKey, setBoardKey] = useState(0);
  const busy = useRef(false);
  const requestId = useRef(0);

  const load = useCallback(async () => {
    const rid = ++requestId.current;
    try {
      const t = await apiGet(`/api/repertoires/${id}/tree`);
      if (rid !== requestId.current) return null;
      setTree(t);
      setError('');
      return t;
    } catch (err) {
      if (rid === requestId.current) setError(err.message);
      return null;
    } finally {
      if (rid === requestId.current) setLoading(false);
    }
  }, [id]);

  useEffect(() => {
    setTree(null);
    setSelectedId(null);
    setWarning('');
    setLoading(true);
    load();
  }, [load]);

  const nodes = tree ? tree.nodes : [];
  const map = useMemo(() => childrenMap(nodes), [nodes]);
  const selected = nodes.find((n) => n.id === selectedId) || null;
  const fen = pendingFen || (selected ? selected.fenAfter : START_FEN);
  const orientation = tree && tree.color === 'b' ? 'black' : 'white';

  // Board's contract is synchronous: accept the drop optimistically, then confirm with the server.
  function onMove(uci) {
    if (busy.current) return false;
    const from = uci.slice(0, 2);
    const to = uci.slice(2, 4);
    const plan = planMove(fen, selectedId, from, to, {
      post: (body) => apiPost(`/api/repertoires/${id}/moves`, body),
      reload: load,
    });
    if (!plan) return false;
    busy.current = true;
    setPendingFen(plan.pendingFen);
    plan.commit().then((r) => {
      busy.current = false;
      setPendingFen(null);
      if (r.ok) {
        setWarning(r.warning);
        setError('');
        setSelectedId(r.node.id);
      } else {
        setError(r.error);
        setBoardKey((k) => k + 1);
      }
    });
    return true;
  }

  async function remove() {
    if (!selected) return;
    if (!window.confirm(`Delete ${selected.san} and every move after it?`)) return;
    try {
      await apiDelete(`/api/repertoires/${id}/nodes/${selected.id}`);
      setSelectedId(selected.parentId ?? null);
      setWarning('');
      await load();
    } catch (err) {
      setError(err.message);
    }
  }

  async function setMain() {
    if (!selected) return;
    try {
      await apiPost(`/api/repertoires/${id}/nodes/${selected.id}/main`);
      await load();
    } catch (err) {
      setError(err.message);
    }
  }

  if (loading) return <div className="page"><p className="muted">Loading…</p></div>;
  if (!tree) return <div className="page"><p className="error" role="alert">{error}</p><Link to="/repertoires">Back to repertoires</Link></div>;

  return (
    <div className="page">
      <h1>{tree.name}</h1>
      {warning && <p className="rep-banner" role="status">{warning}</p>}
      {error && <p className="error" role="alert">{error}</p>}
      <div className="layout-board">
        <BoardArea key={boardKey} fen={fen} orientation={orientation} interactive onMove={onMove} />
        <div className="card stack board-side">
          <p className="muted rep-hint slot-status">Play a move on the board to add it after the selected move.</p>
          <ActionBar
            actions={[
              { icon: 'first', label: 'Start', disabled: selectedId === null, onClick: () => setSelectedId(null) },
              { icon: 'prev', label: 'Back', disabled: !selected, onClick: () => setSelectedId(selected.parentId ?? null) },
              { icon: 'star', label: 'Set main', disabled: !selected || selected.isMain, onClick: setMain },
              { icon: 'trash', label: 'Delete', disabled: !selected, onClick: remove },
            ]}
          />
          {nodes.length === 0 ? (
            <p className="muted">No moves yet. Play your first move on the board.</p>
          ) : (
            <ul className="rep-tree">
              <TreeList map={map} parentId={null} depth={0} selectedId={selectedId} onSelect={setSelectedId} />
            </ul>
          )}
          <div className="row">
            <Link to={`/repertoires/${id}/drill`}>Drill</Link>
            <Link to={`/repertoires/${id}/mistakes`}>Mistakes drill</Link>
            <Link to={`/repertoires/${id}/check`}>Check games</Link>
          </div>
        </div>
      </div>
    </div>
  );
}
