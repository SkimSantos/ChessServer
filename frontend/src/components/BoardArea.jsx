import Board from './Board.jsx';
import { EvalBar } from './Eval.jsx';

// The board with an optional vertical eval bar; full width on phones.
export default function BoardArea({ ev, ...boardProps }) {
  return (
    <div className="board-area slot-board">
      {ev && <EvalBar ev={ev} orientation={boardProps.orientation} />}
      <Board {...boardProps} />
    </div>
  );
}
