import { tryMove } from './tryMove.js';

// Pure move flow for the editor. Returns {pendingFen} synchronously if the move is legal
// (null otherwise) plus `commit`, which POSTs and reloads. commit resolves to
// {ok:true, node, tree, warning} or {ok:false, error}.
export function planMove(fen, parentId, from, to, { post, reload }) {
  const move = tryMove(fen, from, to);
  if (!move) return null;
  return {
    pendingFen: move.fen,
    uci: move.uci,
    async commit() {
      try {
        const res = await post({ parentId, uci: move.uci });
        const tree = await reload();
        return { ok: true, node: res.node, tree, warning: res.warning || '' };
      } catch (err) {
        return { ok: false, error: err.message };
      }
    },
  };
}
