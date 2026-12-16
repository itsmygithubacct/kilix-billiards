# Changelog

All notable changes to Kilix Billiards. Versions follow
[Semantic Versioning](https://semver.org/).

## 0.3.3 - 2026-12-16

### Added

- Linux x86-64 downloads include a new in-game mix with ElevenLabs sound effects.
  Listen for the cue tip, the break, rail rebounds, rolling balls and the pocket return.
- Source builds keep the original procedural sound and work offline.

## 0.3.2 - 2026-12-15

### Changed

- Esc opens the pause menu. Holding Esc or P keeps the menu open until
  you press again.
- Ctrl+C leaves the game running and the camera in place. Use Quit Game
  in the pause menu to save and leave.

## 0.3.1 - 2026-12-15

### Fixed

- In the terminal, Ctrl+C saves the session and quits even when the terminal
  sends a raw control byte or reports C through the base keyboard layout.
- Resizing a terminal during an inline graphics update keeps the frame at
  the correct position.

## 0.3.0 - 2026-12-14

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
- Whole-game replays. Every 8-ball and 9-ball game is recorded shot by shot
  (strike, cue-ball placement, physics steps, result and state hash) and saved
  after each shot as `last-game.kbgr` in the data directory; a resumed game
  keeps recording. `--export-replay OUT` copies it out after checking it, and
  `--verify-replay` now also replays these files bit for bit and names the
  first shot that diverges.

### Changed

- One game session drives both the native GPU window and the terminal, so
  both show the same screens and the same picture.
- The terminal renderer draws the 3D scene on several threads at an adaptive
  internal resolution and composites the interface at full resolution.
- Breaks spread the rack. Physics profile v2 (`content/physics-v2.json`)
  solves contacts that begin within 0.3 ms of each other together and has
  slightly livelier balls, cushions and cloth. Over 200 test racks, about ten
  balls reach a cushion and one is pocketed per break, with one to three on
  about two breaks in three; under v1 it was five cushions and 0.15 balls.
  Racks get tiny seeded imperfections so no two break alike, and breaks start
  at full power (8.5 m/s).
- Physics profile v3 (`content/physics-v3.json`), the default for new games,
  has pockets 5 mm wider in radius and a slightly faster cloth. Over the same
  200 test racks a quarter of breaks pot nothing instead of 35.5%, and a break
  pots 1.21 balls instead of 0.94, with the same 5% scratch rate.
- Physics v1 and v2 stay installed: replays recorded with them still verify,
  and 0.2 match saves are migrated using v1. A saved game holds ball positions
  only, so it resumes with the current profile.
- Preferences and saves moved to `preferences.kbst`, `statistics.kbst` and
  `game.kbsv`. Settings and a between-shots match from 0.2 are migrated
  automatically.
- Documentation rewritten for players; machine-specific release notes removed.
- A build started from anywhere, including a launcher that changes into
  `bin/`, finds the content beside its executable (the checkout root, or
  `../share/kilix-billiards` of an install tree) before the compiled install
  path. `KILIX_BILLIARDS_DATA_DIR` still overrides both.
- The terminal waits longer for the graphics probe and probes once more, so a
  terminal still opening its tab no longer ends the game at once. A terminal
  without Kitty graphics now gets a message instead of a silent exit, a saved
  GPU preference falls back to the terminal where no GPU window can open, and
  an explicit `--renderer=gl` that cannot open one says why.
- `--render-test` and `make contact-sheet` render the shared 3D scene (the
  one the game draws) instead of the 0.2 flat renderer, and `--render-test`
  also takes `--renderer=gl`. The reviewed `tests/scalar-goldens.sha256` was
  regenerated. The 0.2 renderer, HUD, controller, camera and pointer modules
  and their tests were removed.
- Built on Kilix Game SDK revision `a1b8452`, which includes the terminal
  session that restores keyboard and mouse modes cleanly on quit.
- All sound redone, still original procedural synthesis: cue strikes follow
  the shot's power, ball clicks and cushion thuds follow the impact on a
  logarithmic loudness curve with slight pitch variation, pockets play the
  ball running down the return, and there are new sounds for balls rolling on
  the cloth, racking, applause on wins and great shots, and power-meter ticks.
  The room tone and the title and match music are now 8 to 24 second
  seamless loops instead of one-second phrases. A frame keeps the three
  strongest impacts of each kind instead of one.
- Play is more responsive. In Kilix and other terminals that report key
  releases (and the native window), held aim, power and cue-ball keys move
  smoothly and stop on release; a tap is still one fine step. Space while the
  balls roll fast-forwards, and a second press skips to where they stop; Space
  during the computer's turn hurries it. The cue wind-up and the pause after a
  shot are shorter. The terminal renderer starts at a modest resolution, drops
  it at once when a frame runs far over budget, and simulates up to 0.15 s per
  frame so slow frames no longer put the balls into slow motion.

### Fixed

- Saved games now work when `~/.local/share` is a symbolic link.
- Clean GPU release builds link the OpenGL archive from the selected SDK
  output directory. Each build now keeps its own SDK objects, so switching
  compilers or running sanitizers leaves the other builds intact.
- Changing the GPU setting rebuilds objects in a reused output directory.
- The first Wayland window fits the available display, including on scaled
  or rotated displays. Normal exits leave Kitty in a clean state without
  redundant resets.
- No sound reached the speakers. The cue files were 48 kHz but the SDK cue
  bank loads 44.1 kHz WAVs only, so every cue was skipped at load (silently,
  as optional cues) and the sink played silence. The same failures raised
  "AUDIO DEGRADED". The bank is now 44.1 kHz; `--asset-check` and
  `tests/test_audio_assets.c` load it through the SDK and check that playing a
  cue produces sound.
- "AUDIO DEGRADED" now appears only when a cue or loop fails to play, or once
  at start when cue files are missing; merging more sounds than a frame holds
  no longer counts. With no sound sink the game says "AUDIO UNAVAILABLE" once
  and plays silently.
- Simulations are bit-identical across C libraries. The physics, rack and
  shot code used the C library's `sin`, `cos` and `hypot`, whose last bit
  differs between glibc versions, so the reviewed scenario hashes failed in CI
  on a newer Ubuntu. They now use `include/kb_detmath.h` (IEEE add and
  multiply only) and the build disables fused multiply-add. Outcomes and
  final ball positions are unchanged; six scenario hashes were re-pinned.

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
