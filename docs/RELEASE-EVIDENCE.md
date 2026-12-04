# Runtime and Performance Evidence

This file distinguishes repository-enforced evidence from qualification that
requires the Kilix host, a compositor, or release hardware. Passing local tests
must not be represented as hardware qualification.

## Automated evidence

`tests/test_gpu_render.c` creates a real EGL/OpenGL 3.3 context (Mesa surfaceless
when available), compiles the production GL shaders, and calls the same
`kb_gpu_scene` implementation used by the Wayland runtime. It reads the actual
table/balls/cue/HUD color and depth back, checks semantic evidence at 64x64,
127x73, and 257x193, proves rendering leaves authority unchanged, and exercises
frame-state and context-loss errors.

The production-scene test also renders 1,000 changing-power frames with
readback disabled. HUD and settings pixels use scene-owned staging buffers; the
test requires zero allocation/create/destroy deltas and exactly 1,000 bounded
texture updates. It also creates two scenes with independent copied cameras and
proves that mutating one cannot change the other's result. The consolidated
release matrix for the candidate ending at `3a4f5b6` recorded Mesa submit p95
of 0.397748 ms at 257x193. This is useful CPU
submission evidence, not release-GPU frame-pacing qualification.

`tests/test_render.c` renders the production scalar billiards scene at 320x200
and 640x360. It verifies resize bounds, guarded output buffers, distinct table,
ball, pocket, modal, and pointer landmarks, and proves presentation leaves the
physics and match authority hashes unchanged.

`tests/test_gpu_platform.c` strictly checks configure dimension retention and
clamping, ordered keyboard and pointer payload delivery, bounded queue overflow,
and recovery. It also verifies the absolute 60 Hz deadline pacer, late-frame
skip without drift, clock reversal and saturation, explicit vsync/deadline
fallback selection, and a fake-clock suspension campaign with no authority
catch-up. `tests/test_pointer.c` checks coordinate conversion at the pane
origin and edges, table picking, left-drag aim, right-drag orbit, wheel zoom,
and focus-loss button release.

`tests/test_wayland_lifecycle.c` is an environment-sensitive native smoke test.
When the GPU build runs with `WAYLAND_DISPLAY` set, absence or failure is fatal:
it creates and receives the initial configure for a real xdg-shell surface and
EGL context, requests and receives a compositor frame callback, swaps, and
destroys it. It reports an explicit skip
when no compositor was provided, so a headless CI pass cannot be mistaken for
native lifecycle evidence.

`tests/test_performance.c` emits raw thread-CPU measurements and enforces
the implementation budgets on the machine executing the optimized test build:

- ordinary physics tick p95 below 1 ms;
- maximum tick during a deterministic full-rack break below 4 ms;
- no solver exhaustion during that break;
- scalar 320x200 frame p95 below 33.333334 ms;
- render measurement does not change the authority hash.

Retain the complete test log with the candidate revision, compiler flags, CPU,
OS, backend, renderer/driver, and resolution. A single successful developer
machine run is evidence, not a portable performance guarantee.

`tests/test_property.c` is the release authority campaign. It executes 10,000
deterministic seeded, validated shot commands through two independently
initialized worlds. The second world reverses raw collision-candidate insertion
before the mandatory stable sort; the test requires matching final fieldwise
authority hashes. On
every tick it rejects non-finite or out-of-bounds state, overlap beyond the
documented solver tolerance, kinetic-energy increase, solver exhaustion, and
failure to sleep within the shot bound. The reviewed final campaign result is
`property commands=10000 hash=2be5e550c9883237 status=ok` with physics v1 (0.2),
`property commands=10000 hash=7db48dc656db7178 status=ok` with physics v2,
whose wider simultaneity window solves several contacts together, and
`property commands=10000 hash=61792b860ed6b8de status=ok` with physics v3
(0.3). (The
v2 value was `f3fd06c270f5a00c` before the physics switched from the C
library's `sin`, `cos` and `hypot` to the platform-independent versions in
`include/kb_detmath.h`; C libraries differ in the last bit, which made CI's
newer glibc disagree with the reviewed scenario hashes.)

`tests/test_fuzz_smoke.c` runs bounded deterministic mutation and truncation
corpora through replay/save codecs, the physics profile parser, both canonical
rules/table manifest parsers, and
transactional CLI parsing. `tests/test_scenarios.c` loads 19 versioned,
human-readable fixtures that pin physics identity, command, journal/resolution
semantics, qualitative outcomes, and reviewed final authority hashes.

`make check-audio` regenerates every 44.1 kHz PCM16 cue and compares its bytes
with the shipped assets. The semantic bank preserves the original cue IDs and
adds UI-back plus distinct title and match music at the enum tail. Both runtime
backends use the same open/close cue selector, music-scene table, bus routing,
coalescing, and saturating failure diagnostics; the audio runtime test exercises
the title-to-match scene transition through the production mixer contract.

## Isolated package lifecycle

`make test-package-lifecycle` qualifies update and rollback without reading or
writing a real user installation. The gate creates a fresh `mktemp` root,
derives a checksummed prior candidate from the generated portable package, and
publishes candidates through an atomic `current` symlink rename over immutable
release directories. It verifies the installed self-test and assets, exact-byte
rollback, and preservation of separate configuration and saved-state fixtures.

The same deterministic run corrupts a packaged executable without updating its
manifest and injects an interruption after validation but before publication.
Both operations must fail while the prior `current` target remains unchanged.
Temporary roots are removed through the repository's guarded cleanup helper.
That helper resolves targets before deletion, accepts only strict descendants
of the repository or configured temporary root, rejects either root itself and
repository ancestors, and is covered by `tools/test-safe-rm-tree.sh`.

The final consolidated `make release-check` passed portable and GPU normal
tests, ASan/UBSan, strict warning analysis, deterministic packages, installed
execution from `/`, asset/audio regeneration, uninstall safety, the 10,000-shot
property campaign, bounded fuzz smoke, benchmark budgets, and atomic package
lifecycle. `test-build-lane-isolation` additionally proved sanitizer and
analysis builds cannot contaminate the normal binary. Because the system Clang
package was not installed, Debian Clang 19.1.7 was extracted into a
repository-owned build directory; the complete GPU-enabled `test-clang` lane,
including production Mesa rendering and self-tests, passed with it.

## Release qualification evidence

`make contact-sheet` produces a byte-exact scalar matrix at 640x400 for the
named `aim`, `transform`, `clipping`, `depth`, `uv`, `lighting-material`,
`ball-orientation-livery`, `shadow`, and `ui` scenes. These scenes use the
production renderer and the same seed-1337 match/physics descriptions as the
game; the matrix does not contain a second test renderer. The target verifies
`SCALAR-SHA256SUMS` against `tests/scalar-goldens.sha256` and also emits the
production `gl/aim.ppm` evidence and `GL-SHA256SUMS` through a real surfaceless
EGL/OpenGL context.

An intentional scalar visual change is reviewed by generating the contact
sheet, inspecting every affected image, and only then updating
`tests/scalar-goldens.sha256`. Unreviewed byte drift makes `make contact-sheet`
fail. The scalar hashes establish deterministic output; reviewers must still
inspect scalar and GL images for semantic correctness.

## Native hardware qualification (0.2.0)

The 0.2.0 candidate was qualified as a native Wayland/EGL client inside a
Kilix host on a desktop GPU at 1280x720 and 60 Hz. Raw logs were reviewed but
are not part of this repository, because they describe one private machine.
The findings were:

- GPU frame work (scene draw plus swap, measured with
  `KILIX_GPU_FRAME_TRACE`) stayed below 1 ms at p95 over a 300-frame steady
  window at 60.0 Hz.
- A mapped key press (camera orbit) became visible in the host's captured
  output within one 60 Hz period (about 16 ms end to end).
- An early host build lost frames after an idle period because a static,
  visible game stopped committing buffers. The game now keeps visible nested
  presentation advancing through its bounded 60 Hz frame pacer, while
  compositor suspension still disables rendering.
- Quitting with Escape and with each termination signal left no game,
  compositor, capture or broker processes behind.
- Screenshots were inspected as upright, unmirrored and fully populated.

To reproduce on your own machine, run the game inside Kilix with
`KILIX_GPU_FRAME_TRACE=1` and compute percentiles over the `work_ns` values it
prints. The terminal renderer reports equivalent per-frame timings to the file
named by `KILIX_BILLIARDS_FRAME_LOG`.

## 0.3.0 break physics

`tests/test_break.c` plays a full-power break from the head spot over 200 rack
seeds, with a slight seeded aim error. Physics v3, the default for new games,
measured 1.21 balls pocketed per break: 50 breaks pocketed none (25%), 84 one,
47 two, 13 three and 6 four or more, with 10.4 object balls reaching a cushion,
0.72 m spread, 5% scratches and one 8 on the break in 200 (0.5%). Its pockets
are 5 mm wider in radius (0.070 m) and its cloth slightly faster (rolling
friction 0.008). Of the single changes tried, a wider pocket and a faster
cloth each removed a few dry breaks; livelier balls added scratches, and
livelier cushions or a narrower simultaneity window made breaks worse.
With physics v2 it measured 0.94 balls
pocketed per break: 71 breaks pocketed none, 84 one, 32 two, 13 three and none
four or more. About 10.2 object balls reached a cushion, the balls ended 0.71 m
from their centroid on average, 5% of breaks scratched, none pocketed the 8
and all were legal. The same breaks with physics v1 pocket 0.15 balls, reach
5.1 cushions and end 0.42 m apart. The test asserts spread and potting bounds,
that a break does not depend on contact insertion order, the v1 contrast, and
that v3 has fewer dry breaks and more pots than v2 without more scratches.

## 0.3.0 renderer parity and terminal performance

`kilix-billiards --screenshot OUT SCENE [W H] [--renderer=gl|scalar]` renders
the real game screens (title, menus, aiming, spin, overhead, CPU turn, 9-ball,
trick shots, pause, game over and attract mode) through either renderer from
the same scripted session. Rendering the full scene list through both
renderers gave a mean absolute per-channel difference of about 1 to 1.5
percent, with no missing or misplaced elements; `tests/test_scene.c` enforces
a bound on that difference for every build.

The terminal renderer draws the 3D pass on up to eight threads (horizontal
bands, each with an exact sub-frustum) at an internal resolution steered
toward a 40 ms budget, then composites the interface at full resolution.
Menus run at the terminal's frame rate; gameplay adapts its internal scale to
the host CPU.

## Paired scalar/GL named-scene qualification

The release contact-sheet target now renders the named `aim` scene through
both production backends at 640x400 from the same seed-1337 rack, aim state,
HUD state, and authority identity `212313c9bd5b97eb`. The scalar artifact is
byte-pinned in `tests/scalar-goldens.sha256`; the GL artifact and its digest are
generated in the same target invocation. Both artifacts were visually reviewed
on the candidate derived from game revision `c9041a4`: the table, rack, cue,
aim line, called-pocket marker, and HUD are present and semantically aligned.
Backend-specific rasterization is expected, so pixel identity is not required.
