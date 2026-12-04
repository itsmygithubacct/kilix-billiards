# Audio provenance

All Kilix Billiards sound cues are original procedural synthesis defined in
`src/audio.c`. No recorded samples, third-party sound libraries, or generated
model output are used.

## How the cues are made

Every cue is rendered deterministically as 44.1 kHz mono signed PCM16 (the
format the Kilix Game SDK cue bank loads) from:

- damped sinusoid modes (the ring of a resin ball, a rubber cushion, a wooden
  rail, a marimba bar or vibraphone),
- xorshift32 noise through one-pole low- and high-pass filters (transients,
  the rolling rumble, brushes, claps, room air),
- two-operator FM for the electric piano, and additive sines for the bass.

The arithmetic is plain IEEE add, multiply, divide and `floor`, with sine and
exponential written out as polynomials, so the output does not depend on the
platform's math library. Each cue is peak-normalized to a per-cue target so
their levels are consistent; the runtime cue table (`src/audio_runtime.c`)
then balances impacts, UI, beds and music against each other.

| Cue | What it is |
| --- | --- |
| `cue-soft`, `cue-medium`, `cue-hard` | Leather tip on the cue ball, brighter with power |
| `ball-contact-soft/-medium/-hard` (`ball-contact`) | Two balls meeting: a short bright clack |
| `cushion-soft/-medium/-hard` (`cushion`) | Rubber cushion thud with the rail's knock |
| `break` | A hard strike and the rack crackling apart |
| `pocket` | The drop into the pocket, the run down the return, the stop |
| `scratch` | A deeper pocket drop with a low two-note marimba |
| `roll` | Seamless loop of balls rolling on the cloth |
| `rack` | Balls gathered into the triangle |
| `applause` | A small crowd clapping |
| `foul`, `turn`, `win`, `loss` | Marimba and vibraphone phrases |
| `ui-move`, `ui-confirm`, `ui-back`, `power-tick` | Soft wood-block and marimba UI sounds |
| `ambience` | Seamless pool-hall room tone with distant clacks |
| `title-music` | 20 s seamless swing loop in F (piano, walking bass, brushes, vibes) |
| `match-music` | 24 s seamless, quieter loop in E-flat for play |
| `music` | Legacy one-bar loop, kept for compatibility |

Existing cue IDs and file names stay stable for save and replay compatibility;
new cues are appended.

## Reproducing

The WAV files in this directory are generated at volume 90 by
`tools/generate_audio.c`. Run `make generate-audio` to reproduce them and
`make check-audio` to compare them byte-for-byte with a fresh synthesis.
`tests/test_audio_assets.c` loads every file through the SDK bank and checks
that playing them produces audible output.

## Runtime mapping

Physics impulses are measured in milli newton-seconds. Ball contacts below 80
use the soft variant, below 450 the medium one, above that the hard one
(cushions: 120 and 480). Loudness follows the impulse on a logarithmic curve
from 16% to full gain at 1200, so gentle kisses stay audible. Cue strikes pick
their variant and gain from the shot's power. A frame keeps the three
strongest impacts of each kind, pans them by table position, and varies their
pitch by up to 4% so repeated clicks do not sound identical. The rolling loop's
gain and pitch follow the speed of the moving balls.

Copyright 2026 itsmygithubacct. Released under the repository MIT license.
