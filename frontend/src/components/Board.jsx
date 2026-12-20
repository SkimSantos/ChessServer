import { useEffect, useMemo, useRef, useState } from 'react';
import { Chessboard } from 'react-chessboard';
import { Chess } from 'chess.js';
import { tryMove } from '../lib/tryMove.js';

const TARGET_STYLE = {
  background: 'radial-gradient(circle, rgba(0,0,0,0.28) 22%, transparent 24%)',
};
const CAPTURE_TARGET_STYLE = {
  background: 'radial-gradient(circle, transparent 58%, rgba(0,0,0,0.28) 60%)',
};
const SOURCE_STYLE = { backgroundColor: 'rgba(79, 157, 105, 0.45)' };

// Parent owns the FEN. onMove(uci, san) -> boolean; false snaps the piece back.
export default function Board({ fen, orientation = 'white', onMove, arrows = [], interactive = true }) {
  // Square being dragged or tapped (tap a piece, then a target square).
  const [dragFrom, setDragFrom] = useState(null);
  const chessRef = useRef(null);

  // One chess.js instance per FEN, shared by drag and drop.
  const chess = useMemo(() => {
    try {
      chessRef.current = new Chess(fen);
    } catch {
      chessRef.current = new Chess();
    }
    return chessRef.current;
  }, [fen]);

  // A new position (or a board that stops accepting moves) drops any tapped selection.
  useEffect(() => { setDragFrom(null); }, [fen, interactive]);

  const squareStyles = useMemo(() => {
    if (!dragFrom) return {};
    const styles = { [dragFrom]: SOURCE_STYLE };
    for (const m of chess.moves({ square: dragFrom, verbose: true })) {
      styles[m.to] = m.captured ? CAPTURE_TARGET_STYLE : TARGET_STYLE;
    }
    return styles;
  }, [dragFrom, chess]);

  function ownPiece(piece) {
    return !!piece && piece.pieceType[0] === chess.turn();
  }

  function handleSquareClick({ square, piece }) {
    if (!interactive || !onMove) return;
    if (dragFrom && dragFrom !== square) {
      const move = tryMove(chess.fen(), dragFrom, square);
      if (move) {
        setDragFrom(null);
        onMove(move.uci, move.san);
        return;
      }
    }
    setDragFrom(ownPiece(piece) && dragFrom !== square ? square : null);
  }

  function handleDrop({ sourceSquare, targetSquare }) {
    setDragFrom(null);
    if (!interactive || !targetSquare || !onMove) return false;
    const move = tryMove(chess.fen(), sourceSquare, targetSquare);
    if (!move) return false;
    return onMove(move.uci, move.san) !== false;
  }

  const options = {
    position: fen,
    boardOrientation: orientation,
    allowDragging: interactive,
    allowDrawingArrows: false,
    canDragPiece: ({ piece }) => interactive && ownPiece(piece),
    onSquareClick: handleSquareClick,
    onPieceDrag: ({ square }) => setDragFrom(square),
    onPieceDragCancel: () => setDragFrom(null),
    onPieceDrop: handleDrop,
    squareStyles,
    arrows: arrows.map((a) => ({ startSquare: a.from, endSquare: a.to, color: a.color })),
    lightSquareStyle: { backgroundColor: 'var(--sq-light)' },
    darkSquareStyle: { backgroundColor: 'var(--sq-dark)' },
    animationDurationInMs: 150,
  };

  return (
    <div className="board">
      <Chessboard options={options} />
    </div>
  );
}
