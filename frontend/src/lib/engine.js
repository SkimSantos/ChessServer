// In-browser Stockfish (lite, single-threaded) in one shared Web Worker.
const ENGINE_URL = '/stockfish/stockfish-19-lite-single.js';
const DEPTH = 16;

// One UCI "info" line -> {depth, cp} or {depth, mate} from White's POV; null when the line has no
// exact score. sideToMove is 'w' or 'b' (UCI scores are from the side to move).
export function parseInfo(line, sideToMove) {
  const m = /^info .*\bdepth (\d+)\b.*\bscore (cp|mate) (-?\d+)\b(?! (?:lowerbound|upperbound))/.exec(line);
  if (!m) return null;
  const sign = sideToMove === 'b' ? -1 : 1;
  const value = sign * Number(m[3]) || 0;  // || 0 turns -0 into 0
  return m[2] === 'cp' ? { depth: Number(m[1]), cp: value } : { depth: Number(m[1]), mate: value };
}

let worker = null;
let current = null;  // {onUpdate, onError, sideToMove} of the newest analysis
let searching = false;
let stopping = false;  // "stop" sent: output until its bestmove belongs to the old search
let pendingFen = null;  // position to search once the stopped search has finished

function startSearch(w, fen) {
  w.postMessage(`position fen ${fen}`);
  w.postMessage(`go depth ${DEPTH}`);
  searching = true;
}

function getWorker() {
  if (worker) return worker;
  const w = new Worker(ENGINE_URL);
  w.onmessage = (e) => {
    const line = typeof e.data === 'string' ? e.data : '';
    if (line.startsWith('bestmove')) {
      searching = false;
      stopping = false;
      if (pendingFen) {
        const fen = pendingFen;
        pendingFen = null;
        startSearch(w, fen);
      }
      return;
    }
    if (stopping || !current || !line.startsWith('info')) return;
    const score = parseInfo(line, current.sideToMove);
    if (score) current.onUpdate(score);
  };
  w.onerror = () => {
    if (current) current.onError();
    worker = null;
    searching = false;
    stopping = false;
    pendingFen = null;
  };
  w.postMessage('uci');
  worker = w;
  return w;
}

// Analyses fen to a fixed depth, calling onUpdate({depth, cp|mate}) as the search deepens.
// A newer call supersedes this one; the returned function cancels it.
export function analyse(fen, onUpdate, onError) {
  const job = { onUpdate, onError, sideToMove: fen.split(' ')[1] };
  current = job;
  try {
    const w = getWorker();
    if (searching) {
      pendingFen = fen;
      if (!stopping) {
        stopping = true;
        w.postMessage('stop');
      }
    } else {
      startSearch(w, fen);
    }
  } catch {
    onError();
  }
  return () => {
    if (current === job) current = null;
  };
}
