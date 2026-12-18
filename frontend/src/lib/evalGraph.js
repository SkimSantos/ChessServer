export const EVAL_CLAMP = 1000;

export function clampEval(cp) {
  return Math.max(-EVAL_CLAMP, Math.min(EVAL_CLAMP, cp));
}

// Value (centipawns, white's view) after a move; mate wins over cp; null if unknown.
export function evalValue(cp, mate) {
  if (mate !== null && mate !== undefined && mate !== 0) return mate > 0 ? EVAL_CLAMP : -EVAL_CLAMP;
  if (cp === null || cp === undefined) return null;
  return clampEval(cp);
}

// One point per ply 0..n (ply 0 = start, from the first move's evalBefore), White's view.
// Returns [{ply, value, x, y}] with x,y in [0,width]x[0,height]; y=0 is top (white better).
export function graphPoints(moves, width, height) {
  if (!moves || moves.length === 0) return [];
  // Evals are mover-relative; the mover is White on even indices. Convert to White's view.
  const raw = [evalValue(moves[0].evalBefore, moves[0].mateBefore)];
  moves.forEach((m, i) => {
    const v = evalValue(m.evalAfter, m.mateAfter);
    raw.push(v === null ? null : i % 2 === 0 ? v : -v);
  });
  let last = 0;
  return raw.map((v, ply) => {
    const value = v === null ? last : v;
    last = value;
    return {
      ply,
      value,
      x: (ply / moves.length) * width,
      y: ((EVAL_CLAMP - value) / (2 * EVAL_CLAMP)) * height,
    };
  });
}

export function plyFromX(x, width, count) {
  if (width <= 0) return 0;
  return Math.max(0, Math.min(count, Math.round((x / width) * count)));
}
