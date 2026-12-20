import Icon from './Icons.jsx';

// Row of big icon buttons under the board. actions: [{icon, label, onClick, disabled, primary, hidden}].
export default function ActionBar({ actions }) {
  const shown = actions.filter((a) => !a.hidden);
  if (shown.length === 0) return null;
  return (
    <div className="action-bar slot-actions">
      {shown.map((a) => (
        <button
          key={a.label}
          type="button"
          className={`action-bar__btn${a.primary ? ' action-bar__btn--primary' : ''}`}
          onClick={a.onClick}
          disabled={a.disabled}
        >
          <Icon name={a.icon} />
          <span>{a.label}</span>
        </button>
      ))}
    </div>
  );
}
