import { graphPoints, plyFromX } from '../lib/evalGraph.js';

const W = 600;
const H = 120;

export default function EvalGraph({ moves, ply, onSelect }) {
  const pts = graphPoints(moves, W, H);
  if (pts.length === 0) return null;
  const line = pts.map((p) => `${p.x.toFixed(1)},${p.y.toFixed(1)}`).join(' ');
  const cur = pts[Math.min(ply, pts.length - 1)];

  function handleClick(e) {
    const rect = e.currentTarget.getBoundingClientRect();
    if (!rect.width) return;
    onSelect(plyFromX(((e.clientX - rect.left) / rect.width) * W, W, moves.length));
  }

  return (
    <svg
      className="eval-graph"
      viewBox={`0 0 ${W} ${H}`}
      preserveAspectRatio="none"
      role="img"
      aria-label="Evaluation graph"
      onClick={handleClick}
    >
      <rect x="0" y="0" width={W} height={H / 2} className="eval-graph__white" />
      <rect x="0" y={H / 2} width={W} height={H / 2} className="eval-graph__black" />
      <polyline points={line} className="eval-graph__line" fill="none" />
      <line x1={cur.x} x2={cur.x} y1="0" y2={H} className="eval-graph__cursor" />
    </svg>
  );
}
