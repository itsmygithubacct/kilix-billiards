# Audio provenance

All Kilix Billiards sound cues are original procedural synthesis defined in
`src/audio.c`. No recorded samples, third-party sound libraries, or generated
model output are used.

The public cue set covers soft, medium, and hard cue strikes, ball contacts,
and cushion contacts, plus break, pocket, scratch, foul, turn, win, loss,
UI-move, UI-confirm, UI-back, room ambience, legacy music, and distinct title
and match music semantics. Existing cue IDs and the legacy `music` asset remain
stable for migration compatibility. Each cue is
produced deterministically as 48 kHz mono signed PCM16 from integer triangle
oscillators and fixed-seed xorshift32 noise. `kb_audio_write_wav` emits
canonical RIFF/WAVE files when a platform audio backend or release pack needs
materialized assets.

The WAV files in this directory are generated at volume 90 by
`tools/generate_audio.c`. Run `make generate-audio` to reproduce them and
`make check-audio` to compare them byte-for-byte with a fresh synthesis.

Runtime impact mapping accepts integer milliscale impulses. Values below 350
select soft variants, values from 350 through 1199 select medium variants, and
values at or above 1200 select hard variants. A frame coalesces each impact
family to its strongest event, derives deterministic gain, and maps table-space
positions to a clamped -1000..1000 stereo pan. This keeps native and scalar
presentation paths audibly consistent even if their render frame rates differ.

Copyright 2026 itsmygithubacct. Released under the repository MIT license.
