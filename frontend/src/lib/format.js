export function formatDate(iso) {
  if (!iso) return '';
  const d = new Date(iso);
  return Number.isNaN(d.getTime()) ? '' : d.toLocaleDateString();
}

export function formatDateTime(iso) {
  if (!iso) return '';
  const d = new Date(iso);
  return Number.isNaN(d.getTime()) ? '' : d.toLocaleString();
}

const RESULTS = { W: 'Win', D: 'Draw', L: 'Loss' };
export function resultLabel(r) {
  return RESULTS[r] || r || '';
}
