export const WINDOWS = [50, 100, 250, 500];
export const DEFAULT_WINDOW = 100;

export function pct(part, total) {
  return total > 0 ? Math.round((100 * part) / total) : 0;
}

// Segments of a correct / inaccuracy / wrong bar, in percent; empty tallies give no segments.
export function tallySegments(t) {
  if (!t || !t.moves) return [];
  return [
    { key: 'correct', value: t.correct || 0 },
    { key: 'inaccuracy', value: t.inaccuracies || 0 },
    { key: 'wrong', value: t.wrong || 0 },
  ]
    .filter((s) => s.value > 0)
    .map((s) => ({ ...s, pct: (100 * s.value) / t.moves }));
}
