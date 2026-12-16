# Kilix Billiards

A 3D pool game that runs in your terminal. Play 8-ball or 9-ball against a
computer opponent with four skill levels or against a friend on the same
keyboard, practise on an empty table, or work through twelve trick shots.
It runs inside Kilix as a native GPU window, and in any terminal that speaks
the Kitty graphics protocol.

![Lining up a shot with the aim guide](docs/screenshots/aim.jpg)

| | |
| --- | --- |
| ![Title screen](docs/screenshots/title.jpg) | ![Game setup](docs/screenshots/setup.jpg) |
| ![The computer at the table](docs/screenshots/cpu.jpg) | ![9-ball](docs/screenshots/nine.jpg) |
| ![Overhead view](docs/screenshots/overhead.jpg) | ![A trick shot](docs/screenshots/challenge.jpg) |

## Features

- **8-ball and 9-ball** with clear WPA-style rules ([docs/RULES.md](docs/RULES.md)).
  Every foul and turn change is announced with its reason.
- **A computer opponent** at Rookie, Amateur, Pro and Master. It picks shots
  by simulating them on the real physics, plays position and safeties at
  higher levels, and misses like a person: its aim and power errors shrink as
  the level rises.
- **Hot-seat play** for two people at one keyboard.
- **Practice** with undo, a free cue ball and instant re-racks, plus **twelve
  trick shots** with par and star ratings.
- **Real physics**: a fixed 240 Hz simulation with continuous collision
  detection, cushions, pockets, rolling and sliding friction, follow, draw,
  stun and side spin. A full-power break spreads the whole rack and usually
  pockets a ball or more, and no two racks break alike.
- **Aiming aids**: a ghost ball and predicted object-ball and cue-ball paths,
  trimmed down automatically against stronger opponents.
- **Instant replay** of the last shot, a smooth follow camera, an overhead
  view and an attract-mode demo on the title screen. Every 8-ball and 9-ball
  game is also saved as a whole-game replay that `--export-replay` copies out
  and `--verify-replay` replays bit for bit.
- **Sound**: synthesized cue strikes that follow the shot's power, ball clicks
  and cushion thuds scaled by impact, pockets with the ball running down the
  return, rolling on the cloth, the break, racking, applause, UI sounds, a
  pool-hall room tone, and swing title and match music.
- **Saves**: settings, statistics, trick-shot stars and the game in progress
  are kept between sessions ([docs/SAVES.md](docs/SAVES.md)).
- **Keyboard, mouse and gamepad** ([docs/CONTROLS.md](docs/CONTROLS.md)).

## Download and play

Choose a [Linux x86-64 release](https://github.com/itsmygithubacct/kilix-billiards/releases)
for glibc 2.38 or newer. The terminal build runs in Kilix or another terminal
with Kitty graphics. The Wayland build also supports a native GPU window.
Extract the entire archive and run `./bin/kilix-billiards` inside the extracted
directory. Use `pacat`, `pw-play`, `aplay` or `play` for sound.

The executable mixes original game audio with effects made using ElevenLabs.
Listen for the cue tip, the break, rail rebounds, rolling balls and the pocket return.
Playback works offline without an account. The audio is for use in the game.
The [sound effects terms](https://elevenlabs.io/creative-terms) apply to the
generated material, which is excluded from the source tree's MIT license.
The source downloads and local builds use the original procedural audio.

## Requirements

- Linux (or another POSIX system for the terminal renderer).
- A C11 compiler, `make`, `pkg-config` and zlib.
- To play in a terminal: a terminal with the Kitty graphics protocol and
  keyboard protocol, such as Kitty or Kilix.
- For the native GPU window (optional, used automatically when available):
  Wayland, EGL, OpenGL 3.3 and xkbcommon at run time, plus
  `wayland-protocols` and `wayland-scanner` to build. On Debian or Ubuntu:

  ```sh
  sudo apt install build-essential pkg-config zlib1g-dev \
      libwayland-dev wayland-protocols libxkbcommon-dev libegl-dev libgl-dev
  ```

- For sound (optional): one of `pacat`, `pw-play`, `aplay` or sox `play`.

## Build and play

The game depends on the Kilix Game SDK, which is a git submodule, so clone
recursively:

```sh
git clone --recursive https://github.com/itsmygithubacct/kilix-billiards.git
cd kilix-billiards
make
./bin/kilix-billiards
```

If you already cloned without `--recursive`, run
`git submodule update --init --recursive`.

`make` builds the GPU window when its libraries are present and falls back to
the terminal renderer otherwise. `make ENABLE_GPU=0` forces a terminal-only
build, which has no Wayland or OpenGL dependencies. `make test` runs the full
test suite.

## Command line

```text
kilix-billiards                        title screen
kilix-billiards --match                continue the saved game, or start 8-ball
kilix-billiards --practice             straight into practice
kilix-billiards --game 9ball --opponent cpu --difficulty pro
                                       start a specific game
kilix-billiards --renderer=auto|gl|scalar
                                       choose the GPU window or the terminal
kilix-billiards --screenshot OUT.png SCENE [W H] [--renderer=gl|scalar]
                                       render a game screen to a PNG
kilix-billiards --help                 every option
```

`--game` takes `8ball` or `9ball`, `--opponent` takes `cpu` or `human`, and
`--difficulty` takes `rookie`, `amateur`, `pro` or `master`. With
`--renderer=auto` (the default) the game opens a native window when a Wayland
compositor is available and otherwise draws in the terminal; the renderer
choice in Settings applies when no flag is given.

Environment variables:

- `KILIX_BILLIARDS_DATA_DIR`: read game content from this directory instead of
  the one found beside the executable (a checkout's root, or
  `../share/kilix-billiards` of an install tree) or the installed location.
- `XDG_DATA_HOME`: where saves and statistics go (see
  [docs/SAVES.md](docs/SAVES.md)).
- `KILIX_BILLIARDS_THREADS`: number of threads for the terminal renderer
  (default: one per CPU, at most eight).

## Controls at a glance

| Key | Action |
| --- | --- |
| Left / Right | Aim (hold Shift for fine aim) |
| Up / Down | Power |
| Space or Enter | Shoot; while the balls roll, fast-forward, then skip |
| I J K L | Spin; U centres it |
| `[` `]` | Pick the pocket for the 8 |
| Tab | Overhead view |
| R | Replay the last shot |
| G | Aim assist level |
| Esc | Pause menu |
| H | Help |

The mouse aims by dragging on the table, and the power bar, spin widget and
SHOOT button are clickable. Gamepads work too. The full list is in
[docs/CONTROLS.md](docs/CONTROLS.md) and on the in-game help pages.

## Kilix and the Kilix games

[Kilix](https://github.com/itsmygithubacct/kilix) is a GPU-accelerated terminal, and Kilix Billiards is one of the games
built for it on the shared [Kilix Game SDK](https://github.com/itsmygithubacct/kilix-game-sdk).
The SDK provides the terminal and input layers, the software and OpenGL 3D
renderers, audio mixing and crash-safe save storage. This repository holds
only the game itself: rules, physics, AI, art, sound and interface.

Inside Kilix the game opens as a native Wayland window. Other Kilix programs
launch it with `kilix-billiards --match --renderer=auto`, and that command
line is kept stable. In other terminals the same game, screens and controls
are drawn with the Kitty graphics protocol by a multi-threaded software
renderer.

## Install and package

```sh
make
sudo make install                       # into /usr/local
make DESTDIR="$pkgdir" PREFIX=/usr install
```

This installs the executable in `PREFIX/bin`, the manual page in
`PREFIX/share/man/man6`, the game content in `PREFIX/share/kilix-billiards` and
the documentation in `PREFIX/share/doc/kilix-billiards`. `make uninstall` with
the same variables removes only the files it installed, and it refuses to
delete files that were changed after installation.

`make package-portable` and `make package-gpu` build reproducible archives in
`build/`. `make release-check` builds, tests, install-tests and packages both
flavours.

## Development

```sh
make test             # everything below that does not need extra tools
make test-fast        # quick game, persistence and interface checks
make test-physics     # physics calibration and invariants
make test-rules       # 8-ball and 9-ball rules, AI and the game session
make test-render      # software, texture and (when available) OpenGL rendering
make sanitize         # AddressSanitizer and UndefinedBehaviorSanitizer
make test-clang       # the whole suite built with clang
tools/screenshots.sh  # regenerate the README screenshots
```

Game content (physics profile, rules and table) lives in versioned manifests
under `content/` ([docs/CONTENT.md](docs/CONTENT.md)). Test evidence for
releases is described in [docs/RELEASE-EVIDENCE.md](docs/RELEASE-EVIDENCE.md),
and changes are listed in [CHANGELOG.md](CHANGELOG.md).

## License

The source tree is MIT licensed. See [LICENSE](LICENSE). For the original art and sound,
see [assets/graphics/PROVENANCE.md](assets/graphics/PROVENANCE.md) and
[assets/audio/PROVENANCE.md](assets/audio/PROVENANCE.md).
