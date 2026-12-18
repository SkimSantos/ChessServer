import { describe, it, expect, vi, afterEach } from 'vitest';
import { render, screen, cleanup, fireEvent, waitFor } from '@testing-library/react';
import { MemoryRouter } from 'react-router-dom';
import Dashboard from './Dashboard.jsx';

afterEach(() => { cleanup(); vi.unstubAllGlobals(); });

function mockFetch(routes) {
  vi.stubGlobal('fetch', vi.fn(async (path) => {
    const key = Object.keys(routes).find((k) => path.startsWith(k));
    return { ok: true, status: 200, json: async () => routes[key] };
  }));
}

describe('Dashboard', () => {
  it('points to Setup when nothing is analysed', async () => {
    mockFetch({
      '/api/insights/summary': { items: [], coverage: { analyzed: 0, total: 0 } },
      '/api/insights/openings': [], '/api/insights/tactics': [], '/api/insights/blunder-timing': [],
    });
    render(<MemoryRouter><Dashboard /></MemoryRouter>);
    expect(await screen.findByText(/No analysed games yet/)).toBeTruthy();
    expect(screen.getByRole('link', { name: 'Setup' }).getAttribute('href')).toBe('/setup');
  });

  it('splits openings by colour and asks blunder timing for the picked colour', async () => {
    mockFetch({
      '/api/insights/summary': { items: [], coverage: { analyzed: 10, total: 10 } },
      '/api/insights/openings': [
        { family: 'Sicilian Defense', variation: '', color: 'b', games: 5, wins: 0, draws: 0, losses: 5, scorePct: 0 },
        { family: 'Sicilian Defense', variation: '', color: 'w', games: 5, wins: 5, draws: 0, losses: 0, scorePct: 100 },
      ],
      '/api/insights/tactics': [], '/api/insights/blunder-timing': [],
    });
    render(<MemoryRouter><Dashboard /></MemoryRouter>);
    expect(await screen.findByRole('cell', { name: 'Sicilian Defense as Black' })).toBeTruthy();
    expect(screen.getByRole('cell', { name: 'Sicilian Defense as White' })).toBeTruthy();
    const timingUrl = () => fetch.mock.calls.map((c) => c[0]).filter((p) => p.startsWith('/api/insights/blunder-timing')).at(-1);
    await waitFor(() => expect(timingUrl()).toBe('/api/insights/blunder-timing?color=b&family=Sicilian+Defense&relativeTo=book'));
    fireEvent.change(screen.getByLabelText('Opening'), { target: { value: 'w|Sicilian Defense' } });
    await waitFor(() => expect(timingUrl()).toBe('/api/insights/blunder-timing?color=w&family=Sicilian+Defense&relativeTo=book'));
  });

  it('links only missed tactics to puzzles', async () => {
    mockFetch({
      '/api/insights/summary': { items: [], coverage: { analyzed: 3, total: 4 } },
      '/api/insights/openings': [], '/api/insights/blunder-timing': [],
      '/api/insights/tactics': [
        { kind: 'missed', motif: 'fork', sub: 'knight_fork', count: 3, avgDrop: 250 },
        { kind: 'allowed', motif: 'pin', sub: '', count: 2, avgDrop: 200 },
      ],
    });
    render(<MemoryRouter><Dashboard /></MemoryRouter>);
    await screen.findByRole('link', { name: /fork/ });
    expect(screen.getByText('pin')).toBeTruthy();
    expect(screen.queryByRole('link', { name: /pin/ })).toBeNull();
  });

  it('links tactic rows to puzzles by motif', async () => {
    mockFetch({
      '/api/insights/summary': { items: [], coverage: { analyzed: 3, total: 4 } },
      '/api/insights/openings': [], '/api/insights/blunder-timing': [],
      '/api/insights/tactics': [{ kind: 'missed', motif: 'fork', sub: 'knight_fork', count: 3, avgDrop: 250 }],
    });
    render(<MemoryRouter><Dashboard /></MemoryRouter>);
    const link = await screen.findByRole('link', { name: /fork/ });
    expect(link.getAttribute('href')).toBe('/puzzles?motif=fork');
    expect(document.querySelector('.filter-bar__coverage').textContent).toBe('Based on 3 of 4 games from the last 12 months');
  });
});
