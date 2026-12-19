// Numbered SAN tokens; firstPly is the 1-based ply of sans[0] (odd = White).
export function moveTokens(sans, firstPly) {
  return sans.map((san, i) => {
    const ply = firstPly + i;
    const num = Math.ceil(ply / 2);
    if (ply % 2 === 1) return `${num}. ${san}`;
    return i === 0 ? `${num}... ${san}` : san;
  });
}
