# Controls

Kilix Billiards is fully playable from the keyboard.

| Key | Action |
| --- | --- |
| Left / Right or `A` / `D` | Rotate the cue |
| Up / Down | Change shot power |
| `I` / `J` / `K` / `L` | Apply follow, left, draw, or right spin |
| `[` / `]` | Select the called pocket (highlighted in gold) |
| `Tab` or `O` | Toggle the overhead camera |
| `C` / `V` | Orbit the camera left / right |
| `W` / `S` | Raise / lower the camera |
| Hold/release Space | Charge and take the shot |
| Enter | Take the shot at the selected power |
| `P` | Pause or resume |
| `H` | Open or close the full controls help screen |
| Escape | Quit the game |
| `Q` | Unused (does not quit) |
| `G` | Toggle the approximate aim guide |
| `X` | Toggle reduced-motion camera tracking |
| `M` | Mute or unmute the scalar-backend audio |
| `R` | Re-rack in practice, or after game over |

The aiming line is a guide, not a promised trajectory. Spin, cushions, object
ball contacts, and table friction all affect the final path. During ball in
hand, use the arrow keys to position the cue ball and Enter to confirm only when the
placement indicator is valid.

For terminal input to work reliably, keep the game pane focused. On exit the
game restores the terminal modes it changed.

The full help screen is available in both graphics backends. Opening it blocks
gameplay input and stops simulation until it is closed with `H`; Escape still
quits directly from help.
