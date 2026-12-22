# Automatic chess.com sync

## Intent
Keep the saved user's games current without pressing Import. New games are added; stored games
and their analysis are kept.

## Design (approved)
- Server timer: one sync about 60 s after start, then one every 6 h, for the saved username.
- On site open the frontend calls `POST /api/import/sync`.
- Both the timer and the site-open call skip the sync if the last success (stored in
  `settings` as `last_sync:<username>`) or the last attempt (in memory) is under 15 min old,
  or if an import is running.
- Month fix: a past month counts as done only if it was imported at or after the first second
  of the next month (UTC). Earlier imports are fetched again. `import_months.imported_at`
  now records the run's `now`.
- `/api/import/status` and `/api/import/sync` return `lastSync` (ISO-8601 or null). The Setup
  page shows it.

## Non-goals
- Auto repertoires are not regenerated.

## Approaches
- Server timer plus a sync on open (chosen): works with no browser open, and open-time freshness.
- Browser polling only: rejected, because nothing syncs when the site is closed.
- Timer only: rejected, because opening the site could show games up to 6 h old.
