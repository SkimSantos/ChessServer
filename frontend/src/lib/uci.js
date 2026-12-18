export function toUci({ from, to, promotion }) {
  return `${from}${to}${promotion ?? ''}`;
}

export function fromUci(uci) {
  const move = { from: uci.slice(0, 2), to: uci.slice(2, 4) };
  if (uci.length > 4) move.promotion = uci[4];
  return move;
}
