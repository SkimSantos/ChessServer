import { NavLink } from 'react-router-dom';

const LINKS = [
  ['/', 'Dashboard'],
  ['/games', 'Games'],
  ['/puzzles', 'Puzzles'],
  ['/repertoires', 'Repertoires'],
  ['/setup', 'Setup'],
];

export default function NavBar({ onLogout }) {
  return (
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
        <button type="button" className="btn btn--secondary" onClick={onLogout}>
          Log out
        </button>
      </div>
    </nav>
  );
}
