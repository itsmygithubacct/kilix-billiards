# Kilix Billiards

Kilix Billiards is an original terminal-native 3D cue-sports game. It targets
native Wayland/EGL presentation inside Kilix and retains a deterministic scalar
renderer for testing and compatible Kitty-graphics terminals.

The first release implements practice and local hot-seat 8-ball with a fixed
240 Hz simulation, continuous ball collision detection, cushions, pockets,
spin, deterministic shot replay, keyboard controls, and an overhead view.

## Development build

Clone recursively so the exact reviewed Kilix Game SDK revision is present:

```sh
make
make test
make ENABLE_GPU=0       # optional scalar-only build
./bin/kilix-billiards --selftest 1337 100
./bin/kilix-billiards --render-test render.ppm
./bin/kilix-billiards --practice --backend auto
```

Set `KILIX_GAME_SDK_DIR` to test another recursively initialized SDK checkout.
The repository pins the accepted SDK revision as
`third_party/kilix-game-sdk`; `KILIX_GAME_SDK_DIR` remains overridable for
provider integration tests.

When Wayland, EGL, OpenGL, xkbcommon, wayland-protocols, and wayland-scanner are
available, the default build includes the native GPU backend. `ENABLE_GPU=0`
forces a portable scalar-only build; `ENABLE_GPU=1` fails early if its build
dependencies are missing. Runtime `--backend auto` prefers native GPU output,
while `--backend scalar` always uses Kitty graphics.

## Install and package

The default installation prefix is `/usr/local`. A staged package-manager
install does not require privileges:

```sh
make
make DESTDIR="$pkgdir" PREFIX=/usr install
```

The executable is installed in `PREFIX/bin`, the manual in
`PREFIX/share/man/man6`, and immutable game content in
`PREFIX/share/kilix-billiards`. Documentation is installed below
`PREFIX/share/doc/kilix-billiards`. `PREFIX`, `bindir`, `datadir`, `mandir`,
`gamesdatadir`, and `docdir` may all be overridden using standard make
variables. Use the exact same values with `make uninstall`; uninstall removes
only files owned by this project.

`KILIX_BILLIARDS_DATA_DIR` overrides the compiled data directory at runtime.
This is primarily useful to distributors, staged-install tests, and developers.
The game never accepts parent-directory components when resolving content.

Useful maintainer gates are:

```sh
make test             # unit, integration, rules, and deterministic self-test
make sanitize         # AddressSanitizer and UndefinedBehaviorSanitizer
make analyze          # strict warning-clean rebuild and tests
make benchmark        # deterministic 100-shot simulation workload
make test-install     # staged layout, installed execution, and uninstall
make package          # reproducible installed-layout tar archive
make release-check    # complete release gate
```

The generated archive is written below `build/`; it contains an installed
filesystem layout, not vendored source or research material.

## License

MIT. Assets and third-party components retain their recorded licenses.
