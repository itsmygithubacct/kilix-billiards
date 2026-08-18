# Audio provenance

All Kilix Billiards sound cues are original procedural synthesis defined in
`src/audio.c`. No recorded samples, third-party sound libraries, or generated
model output are used.

The public cue set is `break`, `ball-contact`, `cushion`, `pocket`, `foul`, and
`win`. Each cue is produced deterministically as 48 kHz mono signed PCM16 from
integer triangle oscillators and, for the break transient, a fixed xorshift32
noise sequence. `kb_audio_write_wav` emits canonical RIFF/WAVE files when a
platform audio backend or release pack needs materialized assets.

The six WAV files in this directory are generated at volume 90 by
`tools/generate_audio.c`. Run `make generate-audio` to reproduce them and
`make check-audio` to compare them byte-for-byte with a fresh synthesis.

Copyright 2026 itsmygithubacct. Released under the repository MIT license.
