export const LAST_BUCKET = 15;

export function bucketLabel(n) {
  return n >= LAST_BUCKET ? `${LAST_BUCKET}+` : String(n);
}

// Fill missing buckets 0..15 so the histogram always has a full axis.
export function fillBuckets(items, key) {
  const out = Array.from({ length: LAST_BUCKET + 1 }, (_, i) => ({ bucket: i, label: bucketLabel(i), value: 0 }));
  for (const it of items || []) {
    const i = Math.min(Math.max(it.movesAfterExit, 0), LAST_BUCKET);
    out[i].value += it[key] || 0;
  }
  return out;
}
