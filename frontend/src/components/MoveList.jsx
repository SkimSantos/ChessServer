import { useEffect, useRef } from 'react';
import { moveTokens } from '../lib/moveTokens.js';

// Numbered SAN list; firstPly is the 1-based ply of sans[0]. `highlightFrom` marks moves from that
// index on (e.g. the puzzle solution after the game moves). Scrolls to the newest move.
export default function MoveList({ sans, firstPly = 1, highlightFrom = Infinity, emptyText = 'No moves yet.' }) {
  const ref = useRef(null);
  useEffect(() => {
    const el = ref.current;
    if (el) {
      el.scrollLeft = el.scrollWidth;
      el.scrollTop = el.scrollHeight;
    }
  }, [sans.length]);
  if (sans.length === 0) return <p className="muted move-list__empty slot-moves">{emptyText}</p>;
  return (
    <ol className="move-list slot-moves" ref={ref}>
      {moveTokens(sans, firstPly).map((t, i) => (
        <li key={i} className={`move-list__item${i >= highlightFrom ? ' move-list__item--hl' : ''}`}>{t}</li>
      ))}
    </ol>
  );
}
