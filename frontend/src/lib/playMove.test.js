import { describe, expect, it, vi } from 'vitest';
import { planMove } from './playMove.js';

const START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1';

describe('planMove', () => {
  it('returns null for an illegal move', () => {
    expect(planMove(START, null, 'e2', 'e5', { post: vi.fn(), reload: vi.fn() })).toBeNull();
  });

  it('success posts, reloads and returns the new node and warning', async () => {
    const post = vi.fn().mockResolvedValue({ node: { id: 7 }, warning: 'careful' });
    const reload = vi.fn().mockResolvedValue({ nodes: [{ id: 7 }] });
    const plan = planMove(START, null, 'e2', 'e4', { post, reload });
    expect(plan.pendingFen).toContain('4P3');
    const r = await plan.commit();
    expect(post).toHaveBeenCalledWith({ parentId: null, uci: 'e2e4' });
    expect(r).toEqual({ ok: true, node: { id: 7 }, tree: { nodes: [{ id: 7 }] }, warning: 'careful' });
  });

  it('failure reports the error and does not reload', async () => {
    const post = vi.fn().mockRejectedValue(new Error('boom'));
    const reload = vi.fn();
    const r = await planMove(START, 3, 'e2', 'e4', { post, reload }).commit();
    expect(r).toEqual({ ok: false, error: 'boom' });
    expect(reload).not.toHaveBeenCalled();
  });
});
