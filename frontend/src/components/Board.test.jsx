import { describe, it, expect, vi } from 'vitest';
import { render } from '@testing-library/react';

let lastOptions;
vi.mock('react-chessboard', () => ({
  Chessboard: ({ options }) => {
    lastOptions = options;
    return <div data-testid="cb" />;
  },
}));

import Board from './Board.jsx';

const START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1';

describe('Board', () => {
  it('renders without crashing, including an invalid FEN', () => {
    const { container, rerender } = render(<Board fen={START} onMove={() => true} />);
    expect(container.querySelector('.board')).not.toBeNull();
    rerender(<Board fen="garbage" interactive={false} arrows={[{ from: 'e2', to: 'e4', color: '#e05252' }]} />);
    expect(container.querySelector('.board')).not.toBeNull();
    expect(lastOptions.arrows).toEqual([{ startSquare: 'e2', endSquare: 'e4', color: '#e05252' }]);
  });

  it('drop returns false (snap back) when onMove rejects, true when accepted', () => {
    const onMove = vi.fn(() => false);
    const { rerender } = render(<Board fen={START} onMove={onMove} />);
    expect(lastOptions.onPieceDrop({ sourceSquare: 'e2', targetSquare: 'e4' })).toBe(false);
    expect(onMove).toHaveBeenCalledWith('e2e4', 'e4');
    const accept = vi.fn(() => true);
    rerender(<Board fen={START} onMove={accept} />);
    expect(lastOptions.onPieceDrop({ sourceSquare: 'e2', targetSquare: 'e4' })).toBe(true);
  });

  it('illegal drops snap back without calling onMove; non-interactive rejects all', () => {
    const onMove = vi.fn(() => true);
    const { rerender } = render(<Board fen={START} onMove={onMove} />);
    expect(lastOptions.onPieceDrop({ sourceSquare: 'e2', targetSquare: 'e5' })).toBe(false);
    expect(onMove).not.toHaveBeenCalled();
    rerender(<Board fen={START} onMove={onMove} interactive={false} />);
    expect(lastOptions.onPieceDrop({ sourceSquare: 'e2', targetSquare: 'e4' })).toBe(false);
    expect(lastOptions.allowDragging).toBe(false);
  });
});
