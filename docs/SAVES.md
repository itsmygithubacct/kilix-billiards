# Saved data

Settings and the resumable local match are stored separately through
`kilix-state`. Files use bounded, little-endian, versioned payloads inside
crash-safe CRC32 records. They are private to the current user and are written
atomically.

By default data lives below `$XDG_DATA_HOME/kilix-billiards`, or
`~/.local/share/kilix-billiards` when `XDG_DATA_HOME` is unset:

- `settings.kbst` — volume, mute, aim-guide, UI-scale, high-contrast, and
  reduced-motion preferences.
- `match.kbms` — between-shot match authority and all deterministic ball state.

Match-save version 2 binds the payload to the runtime content that created it.
Its header carries the compatibility, physics, rules, and table IDs. All four
must be nonzero, internally consistent, and exactly match the expected typed
runtime content before any decoded match or world is published. The serialized
physics profile must also hash to the header's physics ID.

Version 1 match saves had no content header. They are migrated only when loading
against the canonical default content bundle and when their serialized physics
profile hashes to that default physics ID. This deliberately rejects ambiguous
legacy saves against customized rules, tables, or physics.

Unknown versions or IDs, non-canonical booleans, trailing or truncated data,
invalid physics, and oversized files are rejected. Failed loads leave the
caller's match and world unchanged. In-progress shots are not resume boundaries;
the game should save after resolution, while aiming, or while paused between
shots.
