# Changelog

All notable changes to Kilix Billiards. Versions follow
[Semantic Versioning](https://semver.org/).

## 0.3.0 - unreleased

A full overhaul from a hot-seat 8-ball prototype into a complete game.

### Added

- Title screen with an attract-mode demo, game setup, settings, statistics,
  trick-shot list, five help pages and a pause menu, all usable with the
  keyboard, the mouse and a gamepad.
- Computer opponent with four levels (Rookie, Amateur, Pro, Master). It
  chooses among simulated pots, kicks and safeties, scores the leave at higher
  levels, places the cue ball with ball in hand, and makes level-dependent
  aim, power and spin errors.
- 9-ball, alongside 8-ball, with lowest-ball-first, three-foul and
  9-on-the-break rules.
- Practice mode with undo, free cue-ball placement and re-racks.
- Twelve trick shots with shot limits, par and star ratings.
- Shot prediction: ghost ball, object-ball and cue-ball paths and the first
  cushion bounce, trimmed by the aim-assist setting.
- Spin widget, power meter, clickable SHOOT button, turn and group cards,
  9-ball rail of remaining balls, and banners that explain every foul and turn
  change.
- Instant replay of the last shot, a smooth follow camera with zoom and orbit,
  and an overhead view.
- Statistics (wins and losses per level and game, accuracy, best run, win
  streaks, practice records, trick-shot stars) and a resumable game, saved in
  the user data directory.
- New settings: effects and music volume, aim assist, cloth colour, camera,
  control hints and preferred renderer.
- Original table, room, cue and title art; numbered ball liveries; a stroke
  font for all interface text.
- Command-line options `--game`, `--opponent`, `--difficulty` and
  `--screenshot`; `KILIX_BILLIARDS_THREADS` and `KILIX_BILLIARDS_FRAME_LOG`
  for the terminal renderer.
- README screenshots, CHANGELOG and GitHub Actions CI.

### Changed

- One game session drives both the native GPU window and the terminal, so
  both show the same screens and the same picture.
- The terminal renderer draws the 3D scene on several threads at an adaptive
  internal resolution and composites the interface at full resolution.
- Breaks are stronger: full power now drives the cue ball at 8.5 m/s.
- Preferences and saves moved to `preferences.kbst`, `statistics.kbst` and
  `game.kbsv`. Settings and a between-shots match from 0.2 are migrated
  automatically.
- Documentation rewritten for players; machine-specific release notes removed.

### Compatibility

- `--match`, `--practice`, `--renderer=` / `--backend` and
  `KILIX_BILLIARDS_DATA_DIR` keep their meaning. `--match` now resumes a saved
  game when there is one.

## 0.2.0 - 2026-08

First release.

- Hot-seat 8-ball and practice with a fixed 240 Hz simulation, continuous
  collision detection, cushions, pockets, spin, deterministic replays and an
  overhead view.
- Native Wayland/EGL/OpenGL presentation inside Kilix, with the Kitty-graphics
  software renderer as a fallback.
- Gamepad support, mouse aiming, and settings for volume, UI scale, contrast
  and reduced motion.
- Synthesized sound cues and music.
- Crash-safe settings and match saves bound to the content identities.
- Versioned physics, rules, table and render-asset manifests.
- Reproducible portable and GPU packages, staged install and safe uninstall.
