import { NavLink } from 'react-router-dom';
import Icon from './Icons.jsx';

const LINKS = [
  ['/', 'Dashboard', 'Home', 'home'],
  ['/games', 'Games', 'Games', 'games'],
  ['/puzzles', 'Puzzles', 'Puzzles', 'puzzle'],
  ['/repertoires', 'Repertoires', 'Openings', 'book'],
  ['/stats', 'Stats', 'Stats', 'chart'],
  ['/setup', 'Setup', 'Setup', 'gear'],
];

// Top bar on wide screens; on phones a slim header plus a bottom tab bar (see base.css).
export default function NavBar({ onLogout }) {
  return (
    <>
      <nav className="nav">
        <div className="nav__inner">
          <span className="nav__brand">chessTrain</span>
          <div className="nav__links">
            {LINKS.map(([to, label]) => (
              <NavLink key={to} to={to} end={to === '/'} className="nav__link">
                {label}
              </NavLink>
            ))}
          </div>
          <button type="button" className="btn btn--secondary nav__logout" onClick={onLogout} aria-label="Log out">
            <Icon name="logout" size={18} /><span className="nav__logout-label">Log out</span>
          </button>
        </div>
      </nav>
      <nav className="tabbar" aria-label="Main">
        {LINKS.map(([to, , short, icon]) => (
          <NavLink key={to} to={to} end={to === '/'} className="tabbar__tab">
            <Icon name={icon} />
            <span>{short}</span>
          </NavLink>
        ))}
      </nav>
    </>
  );
}
