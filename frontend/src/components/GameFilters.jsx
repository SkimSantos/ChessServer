// Colour and time-class selects shared by the Dashboard and the Games list.
export default function GameFilters({ color, timeClass, onColor, onTimeClass }) {
  return (
    <>
      <label className="field">
        <span className="field__label">Colour</span>
        <select className="input" value={color} onChange={(e) => onColor(e.target.value)}>
          <option value="">Both</option>
          <option value="w">White</option>
          <option value="b">Black</option>
        </select>
      </label>
      <label className="field">
        <span className="field__label">Time class</span>
        <select className="input" value={timeClass} onChange={(e) => onTimeClass(e.target.value)}>
          <option value="">All</option>
          <option value="bullet">Bullet</option>
          <option value="blitz">Blitz</option>
          <option value="rapid">Rapid</option>
          <option value="daily">Daily</option>
        </select>
      </label>
    </>
  );
}
