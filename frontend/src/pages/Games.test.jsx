import { describe, it, expect, vi, afterEach } from 'vitest';
import { render, screen, cleanup, fireEvent, waitFor } from '@testing-library/react';
import { MemoryRouter } from 'react-router-dom';
import Games from './Games.jsx';

afterEach(() => { cleanup(); vi.unstubAllGlobals(); });

const game = (id) => ({
  id, white: 'hero', black: `opp${id}`, result: 'W', endTime: '2026-12-01T10:00:00Z',
  family: 'Sicilian Defense', variation: '', status: 'analyzed', userColor: 'w', timeClass: 'blitz',
});

describe('Games', () => {
  it('filters by colour and time class and resets to the first page', async () => {
    const fetch = vi.fn(async () => ({ ok: true, status: 200, json: async () => ({ items: [game(1)], total: 60 }) }));
    vi.stubGlobal('fetch', fetch);
    render(<MemoryRouter><Games /></MemoryRouter>);
    await screen.findByText('hero vs opp1');
    expect(fetch.mock.calls.at(-1)[0]).toBe('/api/games?limit=25&offset=0');

    fireEvent.click(screen.getByRole('button', { name: 'Next' }));
    await waitFor(() => expect(fetch.mock.calls.at(-1)[0]).toBe('/api/games?limit=25&offset=25'));

    fireEvent.change(screen.getByLabelText('Colour'), { target: { value: 'b' } });
    await waitFor(() => expect(fetch.mock.calls.at(-1)[0]).toBe('/api/games?limit=25&offset=0&color=b'));

    fireEvent.change(screen.getByLabelText('Time class'), { target: { value: 'rapid' } });
    await waitFor(() =>
      expect(fetch.mock.calls.at(-1)[0]).toBe('/api/games?limit=25&offset=0&color=b&timeClass=rapid'));
  });
});
