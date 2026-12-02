# Saved data

Preferences, statistics and the resumable game are stored through the Kilix
Game SDK's `kilix-state` store. Each file holds a bounded, little-endian,
versioned payload inside a crash-safe CRC32 record, is written atomically and
is private to the current user.

Data lives in `$XDG_DATA_HOME/kilix-billiards`, or
`~/.local/share/kilix-billiards` when `XDG_DATA_HOME` is unset:

- `preferences.kbst`: volumes, mute, aim assist, cloth colour, camera, reduced
  motion, high contrast, control hints and the preferred renderer.
- `statistics.kbst`: wins and losses against each CPU level in 8-ball and
  9-ball, games with a friend, shots, pots, fouls, best run, win streaks,
  practice records and the best star rating for every trick shot.
- `game.kbsv`: the game in progress, offered as **Continue** on the title
  screen. It records the game type, opponent, CPU level, rules state, ball
  positions and aim. It is written between shots and when you quit, and is
  removed when the game ends.

Unknown versions, trailing or truncated data and invalid values are rejected
and the game starts from defaults; a damaged file never prevents play.

## Earlier versions

Version 0.2 stored `settings.kbst` and `match.kbms` in the same directory.
When `preferences.kbst` does not exist yet, 0.3 reads its volumes, mute,
aim-guide, contrast and motion settings from `settings.kbst`, which is left
untouched. A hot-seat 8-ball match saved between shots in `match.kbms` is
converted once into a resumable game, and the old record is then removed so
it is not resumed twice. It is decoded with the 0.2 physics (version 1) and
then continues with the current physics. Match saves are bound to the content identities
(physics, rules and table) that created them and are only migrated against
the matching canonical content.
