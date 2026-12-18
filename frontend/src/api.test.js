import { describe, it, expect, vi, beforeEach } from 'vitest';
import { apiGet, apiPost, ApiError, setUnauthorizedHandler } from './api.js';

function reply(status, body) {
  return Promise.resolve({
    ok: status >= 200 && status < 300,
    status,
    json: () => Promise.resolve(body),
  });
}

describe('api', () => {
  beforeEach(() => vi.restoreAllMocks());

  it('calls the unauthorized handler once and throws ApiError on 401', async () => {
    const handler = vi.fn();
    setUnauthorizedHandler(handler);
    vi.stubGlobal('fetch', vi.fn(() => reply(401, { error: 'unauthorized' })));
    const err = await apiGet('/api/settings').catch((e) => e);
    expect(err).toBeInstanceOf(ApiError);
    expect(err.status).toBe(401);
    expect(handler).toHaveBeenCalledTimes(1);
  });

  it('returns null on 204', async () => {
    vi.stubGlobal('fetch', vi.fn(() => Promise.resolve({ ok: true, status: 204 })));
    expect(await apiGet('/api/x')).toBeNull();
  });

  it('sends JSON bodies with credentials and surfaces the server error message', async () => {
    const f = vi.fn(() => reply(400, { error: 'invalid username' }));
    vi.stubGlobal('fetch', f);
    const err = await apiPost('/api/login', { password: 'x' }).catch((e) => e);
    expect(err.message).toBe('invalid username');
    expect(err.status).toBe(400);
    const [, opts] = f.mock.calls[0];
    expect(opts.method).toBe('POST');
    expect(opts.body).toBe('{"password":"x"}');
    expect(opts.headers['Content-Type']).toBe('application/json');
    expect(opts.credentials).toBe('same-origin');
  });
});
