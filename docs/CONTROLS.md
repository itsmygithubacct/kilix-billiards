# Controls

Kilix Billiards plays fully from the keyboard, the mouse or a gamepad, and
you can mix them freely. The in-game help (`H` or `F1`) has the same
information on five pages.

## Menus

| Input | Action |
| --- | --- |
| Up / Down | Move the selection |
| Left / Right | Change a value (setup and settings) |
| Enter or Space | Select |
| Escape or Backspace | Back |
| Mouse | Hover to select, click to choose |
| `Q` | Quit from the title screen |

The title screen starts an attract-mode demo after about 30 seconds without
input. Any key returns to the menu.

## At the table

| Key | Action |
| --- | --- |
| Left / Right or `A` / `D` | Aim: tap for one fine step, hold to sweep (speeds up the longer you hold) |
| Shift + aim, or `F` | Fine aim |
| Up / Down | Set power (tap or hold; a soft tick marks every tenth) |
| Space or Enter | Shoot; while the balls roll, press once to fast-forward and again to skip to where they stop |
| Space or Enter (CPU's turn) | Hurry the computer along |
| `I` / `K` | Strike high (follow) / low (draw) |
| `J` / `L` | Left / right side spin |
| `U` | Centre the cue tip |
| `E` / `B` | Raise / lower the cue butt |
| `[` / `]` | Choose the pocket for the 8 |
| `Tab` or `O` | Toggle the overhead view |
| `C` / `V` | Orbit the camera |
| `W` / `S` | Tilt the camera |
| `-` / `=` | Zoom out / in |
| `G` | Cycle the aim assist (auto, off, basic, full) |
| `R` | Instant replay of the last shot |
| `M` | Move the cue ball (behind the line before the break, anywhere in practice) |
| `N` | New rack (practice) or restart (trick shots) |
| Backspace | Undo the last shot (practice) |
| Escape or `P` | Pause menu |
| `H` or `F1` | Help |
| Ctrl+C | Leave the game running. Choose Quit Game in the pause menu to save and exit. |

### Ball in hand

Move the cue ball with the arrow keys (hold to glide, or drag it with the
mouse) and press Enter to place it. The ring around it turns red when the spot is not legal:
overlapping another ball, off the table, or outside the kitchen after a
scratch on the break.

## Mouse

| Mouse | Action |
| --- | --- |
| Left drag on the table | Aim at the pointer |
| Click or drag the power bar | Set power |
| Click the cue-ball widget | Set spin where you click |
| Click SHOOT | Play the shot |
| Drag the cue ball (ball in hand) | Place it, release to confirm |
| Right drag | Orbit the camera |
| Wheel | Zoom |

## Gamepad

Linux joysticks are discovered while either renderer is running and follow
the usual Linux button and axis order.

| Gamepad | Action |
| --- | --- |
| Left stick left / right | Aim |
| Left stick up / down | Power |
| A | Shoot; confirm in menus and ball in hand |
| B | Back |
| D-pad | Spin |
| X | Centre the cue tip |
| Y | Toggle the overhead view |
| Right stick | Move the camera |
| Right-stick click | Fine aim |
| Left / right shoulder | Choose the pocket for the 8 |
| Start | Pause |
| Select | Help |

The stick dead zone is 8000 joystick units. Held directions repeat after
350 ms and every 90 ms after that. Unplugging a controller, losing focus or
closing the game releases every held input.

## Aiming aids

The dashed line runs to the first ball the cue ball will hit, and the ghost
ring shows where the two balls meet. Full assist adds the object ball's path
(gold), the cue ball's path after contact (blue) and the first cushion
bounce; basic assist shows only a short stub of the object ball's path. With
aim assist on auto, games against a Pro or Master CPU use basic assist and
everything else uses full. The guide is a prediction: spin, cushions and
throw still change the result.

In the terminal, keep the game pane focused. The game restores every terminal
mode it changed when it exits.

## Held keys

In Kilix, kitty and the native window, which report key releases, held aim,
power and placement keys move smoothly from the next frame on and stop the
moment you let go. Terminals that only send key repeats fall back to stepping
on each repeat.
