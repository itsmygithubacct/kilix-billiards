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
./bin/kilix-billiards --selftest 1337 100
./bin/kilix-billiards --render-test render.ppm
```

Set `KILIX_GAME_SDK_DIR` to test another recursively initialized SDK checkout.
The repository pins the accepted SDK revision as
`third_party/kilix-game-sdk`; `KILIX_GAME_SDK_DIR` remains overridable for
provider integration tests.

## License

MIT. Assets and third-party components retain their recorded licenses.
