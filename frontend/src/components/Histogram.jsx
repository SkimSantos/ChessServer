import { fillBuckets } from '../lib/histogram.js';

export default function Histogram({ items, valueKey, label }) {
  const buckets = fillBuckets(items, valueKey);
  const max = Math.max(1, ...buckets.map((b) => b.value));
  return (
    <div className="histogram" role="img" aria-label={label}>
      {buckets.map((b) => (
        <div className="histogram__col" key={b.bucket} title={`${b.label} moves after exit: ${b.value}`}>
          <span className="histogram__count num">{b.value || ''}</span>
          <div className="histogram__bar" style={{ height: `${(b.value / max) * 100}%` }} />
          <span className="histogram__label num">{b.label}</span>
        </div>
      ))}
    </div>
  );
}
