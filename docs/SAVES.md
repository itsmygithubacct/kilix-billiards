# Saved data

Settings and the resumable local match are stored separately through
`kilix-state`. Files use bounded, little-endian, versioned payloads inside
crash-safe CRC32 records. They are private to the current user and are written
atomically.

By default data lives below `$XDG_DATA_HOME/kilix-billiards`, or
`~/.local/share/kilix-billiards` when `XDG_DATA_HOME` is unset:

- `settings.kbst` — volume, mute, aim-guide, and render-scale preferences.
- `match.kbms` — between-shot match authority and all deterministic ball state.

Unknown versions, non-canonical booleans, truncated data, invalid physics, and
oversized files are rejected. Failed loads must leave the running game state
unchanged. In-progress shots are not intended as resume boundaries; the game
should save after resolution, while aiming, or while paused between shots.
