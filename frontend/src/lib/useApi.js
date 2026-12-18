import { useEffect, useState } from 'react';
import { apiGet } from '../api.js';

// Tolerates either a bare array or an {items: [...]} envelope.
export function asItems(d) {
  if (Array.isArray(d)) return d;
  if (d && Array.isArray(d.items)) return d.items;
  return [];
}

// null path = idle. Returns {data, loading, error}.
export function useApi(path) {
  const [state, setState] = useState({ data: null, loading: !!path, error: '' });
  useEffect(() => {
    if (!path) {
      setState({ data: null, loading: false, error: '' });
      return undefined;
    }
    let cancelled = false;
    setState((s) => ({ ...s, loading: true, error: '' }));
    apiGet(path).then(
      (data) => !cancelled && setState({ data, loading: false, error: '' }),
      (err) => !cancelled && setState({ data: null, loading: false, error: err.message }),
    );
    return () => { cancelled = true; };
  }, [path]);
  return state;
}
