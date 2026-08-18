# Controls

Kilix Billiards is fully playable from the keyboard and supports direct mouse aiming.

| Mouse | Action |
| --- | --- |
| Left click and drag | Place the aiming pivot and rotate the cue toward the pointer |
| Right click and drag | Orbit the camera around the clicked table point |
| Mouse wheel | Zoom the camera in or out |

| Key | Action |
| --- | --- |
| Left / Right or `A` / `D` | Rotate the cue |
| Hold `F` while aiming | Fine aim adjustment |
| `E` / `B` | Raise / lower cue elevation |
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
| `Z` | Open keyboard settings (volume, UI scale, contrast, and motion) |
| `R` | Re-rack in practice, or after game over |

## Gamepad

Linux gamepads are discovered while either renderer is running. The same
semantic action map, dead zone, held-repeat clock, and disconnect release path
is used by both keyboard and gamepad input. The default layout follows the
Linux joystick button/axis convention:

| Gamepad control | Action |
| --- | --- |
| Left stick left / right | Rotate the cue |
| Left stick up / down | Increase / decrease power |
| Right stick | Orbit the camera |
| D-pad | Apply spin |
| A (hold/release) | Charge and take the shot; confirm ball placement |
| B | Back/close a modal |
| X | Spin modifier |
| Y | Toggle overhead camera |
| Left / right shoulder | Previous / next called pocket |
| Select | Help |
| Start | Pause/resume |
| Right-stick button | Fine aim |

The axis dead zone is 8000 joystick units. Held directional controls repeat
after 350 ms and every 90 ms thereafter. Unplugging a controller, losing
focus, or closing the game releases every held action, including shot charge.

The aiming line is a guide, not a promised trajectory. Spin, cushions, object
ball contacts, and table friction all affect the final path. During ball in
hand, use the arrow keys to position the cue ball and Enter to confirm only when the
placement indicator is valid.

For terminal input to work reliably, keep the game pane focused. On exit the
game restores the terminal modes it changed.

The full help screen is available in both graphics backends. Opening it blocks
gameplay input and stops simulation until it is closed with `H`; Escape still
quits directly from help. In compact terminal panes the scalar help screen uses
a two-column control index so every binding remains visible without scrolling.
UI Scale changes the footprint of HUD and modal presentation in both graphics
backends. High Contrast adds bright panel boundaries and maximizes text/panel
separation. Camera shake is not used in this release, so no shake control is
needed; Reduced Motion disables action-camera tracking.
