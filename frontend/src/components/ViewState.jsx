// Shared loading / error / empty wrapper for data views.
export default function ViewState({ loading, error, empty, emptyText, children }) {
  if (loading) return <p className="muted">Loading…</p>;
  if (error) return <p className="error" role="alert">{error}</p>;
  if (empty) return <p className="muted">{emptyText}</p>;
  return children;
}
