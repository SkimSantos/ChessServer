// score: {cp} or {mate} from White's POV (mate > 0: White mates), or {result: '1-0'|'0-1'|'1/2'}.
// Returns the short text, a sentence, and White's share of the bar (0..100).
export function evalLabel(score) {
  if (score.result === '1/2') return { text: '½-½', detail: 'Draw', whitePct: 50 };
  if (score.result) {
    const white = score.result === '1-0';
    return { text: score.result, detail: `Checkmate · ${white ? 'White' : 'Black'} wins`, whitePct: white ? 100 : 0 };
  }
  if (score.mate !== undefined) {
    const white = score.mate > 0;
    const n = Math.abs(score.mate);
    return { text: `${white ? '' : '-'}M${n}`, detail: `${white ? 'White' : 'Black'} mates in ${n}`, whitePct: white ? 100 : 0 };
  }
  const cp = score.cp;
  const abs = Math.abs(cp);
  const side = cp > 0 ? 'White' : 'Black';
  let detail = 'Equal';
  if (abs >= 400) detail = `${side} is winning`;
  else if (abs >= 150) detail = `${side} is better`;
  else if (abs >= 50) detail = `${side} is slightly better`;
  const pawns = Math.round(cp / 10) / 10;  // never "-0.0"
  const text = pawns > 0 ? `+${pawns.toFixed(1)}` : pawns < 0 ? pawns.toFixed(1) : '0.0';
  // Winning-chance curve (same constant as the backend's winPercent).
  const whitePct = 50 + 50 * (2 / (1 + Math.exp(-0.00368208 * cp)) - 1);
  return { text, detail, whitePct };
}
