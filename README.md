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
mkdir -p build/render-evidence
./bin/kilix-billiards --render-test build/render-evidence aim --renderer=scalar
./bin/kilix-billiards --practice --renderer=auto
```

Set `KILIX_GAME_SDK_DIR` to test another recursively initialized SDK checkout.
The repository pins the accepted SDK revision as
`third_party/kilix-game-sdk`; `KILIX_GAME_SDK_DIR` remains overridable for
provider integration tests.

When Wayland, EGL, OpenGL, xkbcommon, wayland-protocols, and wayland-scanner are
available, the default build includes the native GPU backend. `ENABLE_GPU=0`
forces a portable scalar-only build; `ENABLE_GPU=1` fails early if its build
dependencies are missing. Runtime `--renderer=auto` prefers native GPU output,
while `--renderer=scalar` always uses Kitty graphics. The older `--backend`
spelling remains available for Kilix 0.2 host integration.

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
only files owned by this project. Installs record checksums in a private
manifest below the documentation directory. Uninstall refuses to remove
locally modified files or replacement symlinks, reports them, and exits with a
failure status so package tooling cannot silently discard administrator work.

`KILIX_BILLIARDS_DATA_DIR` overrides the compiled data directory at runtime.
This is primarily useful to distributors, staged-install tests, and developers.
The game never accepts parent-directory components when resolving content.

Useful maintainer gates are:

```sh
make test             # unit, integration, rules, and deterministic self-test
make test-fast        # quick controller, game, persistence, and UI checks
make test-physics     # calibrated physics and invariant checks
make test-rules       # 8-ball rules and match transitions
make test-replay      # replay verification and malformed-input checks
make test-render      # scalar, texture, and optional Mesa GL rendering
make contact-sheet    # reviewed scalar golden matrix and production-GL evidence
make test-platform    # backend selection and platform event seams
make test-assets      # regenerate and byte-compare shipped audio
make test-clang       # isolated full-suite build using clang
make sanitize         # AddressSanitizer and UndefinedBehaviorSanitizer
make analyze          # strict warning-clean rebuild and tests
make benchmark        # deterministic 100-shot simulation workload
make test-install     # staged layout, installed execution, and uninstall
make test-uninstall-safety # prove modified installed files are preserved
make test-package-lifecycle # isolated update, rollback, and failure qualification
make package-portable # reproducible scalar artifact; also the `package` default
make package-gpu      # reproducible native Wayland/EGL/OpenGL artifact
make package-all      # build both explicitly named 0.2.0 artifacts
make release-check    # build, test, install-test, and package both flavors
```

`./bin/kilix-billiards --rules-test` runs deterministic illegal-break and
called-eight resolution fixtures through the production match state machine.

The archives are written as `build/kilix-billiards-0.2.0-portable.tar.gz` and
`build/kilix-billiards-0.2.0-gpu.tar.gz`. Each is built in an isolated directory
and contains a `DEPENDENCIES.txt` describing its runtime contract. The portable
package is always compiled with `ENABLE_GPU=0`; its packaging gate rejects any
Wayland, EGL, OpenGL, or xkbcommon dynamic dependency. `package-gpu` and the full
`release-check` fail early when the native GPU build dependencies are absent.
Recursive cleanup targets are canonicalized and reject the filesystem root or
the source worktree, including when build-directory variables are overridden.

The generated archive is written below `build/`; it contains an installed
filesystem layout, not vendored source or research material.

`make test-package-lifecycle` uses only a fresh `mktemp` root. It installs a
valid prior candidate, atomically publishes the current portable package,
executes its installed self-test and asset check, and rolls back to the exact
prior bytes. It also proves that checksum-tampered and deliberately interrupted
updates leave the previously published candidate unchanged. Configuration and
saved-state fixtures live outside the immutable release roots and must retain
their byte hashes throughout the sequence.

## License

MIT. Assets and third-party components retain their recorded licenses.
