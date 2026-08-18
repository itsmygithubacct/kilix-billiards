# 0.2.0 Runtime and Performance Evidence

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
`property commands=10000 hash=2be5e550c9883237 status=ok`.

`tests/test_fuzz_smoke.c` runs bounded deterministic mutation and truncation
corpora through replay/save codecs, the physics profile parser, both canonical
rules/table manifest parsers, and
transactional CLI parsing. `tests/test_scenarios.c` loads 19 versioned,
human-readable fixtures that pin physics identity, command, journal/resolution
semantics, qualitative outcomes, and reviewed final authority hashes.

`make check-audio` regenerates every 48 kHz PCM16 cue and compares its bytes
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

The historical runs below retain failed and superseded evidence. The final
sections record the hardware, lifecycle, performance, and paired-render
qualifications that close those earlier findings.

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

## Local Kilix 0.2.0 hardware run

On 2026-08-18, game revision `a1a51e3` with SDK provider `8ee2124` was launched
through the candidate shared Wayland/PipeWire host at 1280x720 and 30 Hz. The
capability probe reported renderer `NV166`, render node `/dev/dri/renderD128`,
and both DMA-BUF and PBO support. The game remained live as a native xdg/EGL
client and the host reported `content-ready=changed`.

Process inspection confirmed the capture helper was running in
`--dmabuf-server` mode. Host debug telemetry reported `wire=0kbps`; the local
presenter used the frame-socket GPU-import command and did not serialize CPU
pixels into the terminal protocol. This establishes the intended zero-copy
transport for the idle initial scene on this machine.

A requested 60 Hz capture failed format negotiation against the current host
closure, whose capture sink advertised a 30 Hz maximum. The 30 Hz run succeeded.
Therefore this is useful Gate B transport evidence, but it does **not** satisfy
the 60 Hz performance/latency qualification or the input-driven DMA-BUF trace.
Those items remain open until the host closure and game are qualified together
at the negotiated release rate.

Closing two qualification panes through Kitty removed the windows but left the
detached host session, game, and capture process groups alive. The two exact
test groups were terminated manually; the active acceptance window was not.
This fails the host lifecycle/orphan portion of Gate F and must be fixed in the
0.2.0 host/session integration before release approval. It is recorded here so
a visually successful launch cannot obscure the teardown defect.

A later isolated-host reproduction on 2026-08-18 kept the native game and
capture helper alive but delivered exactly one initial black frame to the
Kilix pane; no subsequent content-ready frame arrived. The same candidate was
visible and playable through the independent scalar terminal path. Native GPU
mode therefore remains unqualified and must not be selected for the 0.2.0
release until the host capture/content-readiness regression is corrected and
the input-driven scene is visibly requalified. Repository EGL/Mesa tests do not
supersede this failed end-to-end evidence.

The host regression was subsequently corrected on the isolated 0.2.0 host
branch and promoted as host commits `c25b619` and `e5c3118`, with nested Kitty
commit `d3d677423`. Kitty now copies an imported producer DMA-BUF into a
Kitty-owned GPU texture, completes the device-local operation, and releases the
producer lease in the same import command. The launch contract also verifies
that DMA-BUF import mode is exported before Kitty starts, while bounded failure
telemetry distinguishes receive, EGL-context/import, framebuffer, blit, and
completion failures.

With that correction, an input-driven 1280x720 run sustained 29.7 capture and
blit frames per second against a 30 Hz host, reached 32 consecutive
ready/lease/ack cycles, and reported zero import declines, import failures, or
Weston dequeue failures. This supersedes the one-black-frame transport failure,
but does not close Gate F: the normal pane-close route still needs an orphan-free
qualification, and 60 Hz remains unproven because the current capture closure
is capped at 30 Hz.

The final coordinated host candidate `a299247`, with nested Kitty
`363a3d8af0`, removes that ceiling and closes the observed lifecycle failure.
The pinned Weston PipeWire producer, capture consumer, and injected-input
pacer now negotiate a wildcard nominal rate with a 60 Hz maximum. DMA-BUF
descriptor receipt has a bounded 100 ms deadline, and explicit pane closure
terminates its brokered process tree before removing the frontend. The shared
GPU host exits five seconds after its final lease while active leases suppress
that timeout.

An end-to-end run of game candidate `8900317` at 1280x720 sustained
59.2--60.0 capture and blit frames per second during continuous injected camera
input. Keyboard input, right-button camera drag, left-button aim drag, and wheel
zoom all crossed the real private Weston seat. The capture reached at least 128
consecutive ready/lease/ack cycles, app stderr remained empty, and host telemetry
reported `wire=0kbps`. The containing Kilix window was resized live to 1280x800
and 1600x900 without terminating or stalling the game.

The same run was closed through Kitty's explicit `close-window` path. The game,
app runner, and capture helper exited immediately; after the bounded idle grace,
the GPU broker, Weston, PipeWire, and broker socket were all absent in the
nine-second audit. This supersedes the earlier 30 Hz and orphan-failure evidence
for Gate B and the exercised Gate F pane-close path.

Host candidate `be08ae5` subsequently unified SIGINT, SIGTERM, SIGHUP, and
SIGQUIT handling so the application runner unwinds through its existing resource
cleanup and the shared GPU broker terminates and waits for PipeWire and Weston
before removing its socket and runtime directory. Nine focused unit/subprocess
tests passed. A real isolated-host sweep sent each of the four signals in turn;
for every signal, the broker and both child processes exited within eight
seconds and the control socket/runtime directory were absent. The visible
acceptance game was not used or disturbed by this destructive lifecycle test.

An earlier same-scene scalar/GL contact-sheet attempt remained open. On game
revision `fe4e63a`, the named scalar `aim` scene rendered at 640x400 with SHA-256
`764364e0187af844e3073a688e07a0678fe896c528ee6f06c50636f4e959a265` and passed
visual review; the production Mesa GL scene test also passed with submit p95
0.771318 ms. The GL harness does not yet emit a provenance-bound artifact for a
named scene, so these results must not be represented as the required paired
contact sheet. The later paired qualification below supersedes that incomplete
attempt. Publication availability and release authority remain separate Gate F
items.

## Final 60 Hz frame-work and input-to-visible qualification

On 2026-08-18, game revision `1abe1e7` with SDK provider `569fd00` was
qualified through host revision `b4c4987` and nested Kitty revision `5943174`
on the NV166 release GPU at a negotiated 1280x720 and 60 Hz. A fresh Kitty
process and shared GPU host used the same private `KILIX_SESSION_HOME`; the
capture trace reported producer transform 0 and continuous DMA-BUF
ready/lease/ack progression. The user-facing window and retained asymmetric
screenshot showed an upright, unmirrored HUD and the expected table direction.

Frame work was measured by the game's `KILIX_GPU_FRAME_TRACE` interval around
the production GL scene draw and diagnostic swap. The longest steady 60 Hz
block after activation contained frames 177--398: 222 samples over 3.677225403
seconds (60.0997 Hz). Using nearest-rank p95 over those raw `work_ns` values,
GPU frame work p95 was **0.831021 ms**.

The original input-latency calculation for this run used a `g` key press and
the next capture ACK. That key is not mapped by the game, so it did not require
a visible state change and the ACK could only describe the continuously
animated stream. The former 14.470853 ms number is invalid as input-to-visible
evidence and is retained here only to make the superseded methodology explicit.

Bounded raw evidence is retained under
`~/.local/gpu_terminal/kilix/state/gate-f-20260818-qualified-final/`:
`game-frame-work.raw.log` SHA-256 `4799f317771f382ab64d7308cd96051dcd5ed5cad64402b1362188d60651e993`,
`apprun-input.raw.log` `79c091b3024c579b3cf361a43cc7eb69c377a5a6918c918b1dc115ad7eb59672`,
`capture-lease-ack.raw.log` `da0b939b5979e1140c66b7192922c5ea0ce20658da4856a2e5f9b46c7c19a55f`,
and `orientation.png` `6ea439cba977a03135efaccebbfab11ca6c8e19b57e3732f55b0f5387d4246b0`.

## Exact-final hardware requalification

An exact-final rerun on 2026-08-18 used game revision `5b75097`, SDK provider
`e923833`, host revision `b4c4987`, and nested Kitty revision `5943174`. The
game was rebuilt at that revision. Fresh source-Kitty processes used matched
private outer/child session roots, 1280x720 size, and a requested 60 Hz rate.
Critically, `KILIX_GPU_DMABUF_IMPORT=1` was present in the outer Kitty process
environment before its child was created. This supersedes the preceding failed
attempt, whose outer process omitted that required launch-contract flag.

PipeWire negotiated format 8 at 1280x720. The retained transport trace contains
1,301 ready, lease, and ACK events with zero declines. An input-driven steady
block covered frames 982--1161: 180 samples in 2.983332420 seconds, or
60.000018 Hz. Its nearest-rank GPU frame-work p95 was **0.829824 ms**.

The retained user-facing screenshot was visually inspected: HUD text is upright
and readable left-to-right, the cue and table direction are unmirrored, and the
full 1280x720 viewport is populated. The attempted latency sample again used
unmapped `g`, and its input timestamps were from a later launch than the
retained game/capture traces. The former 1,925.207461 ms claim is therefore
invalid rather than a release regression. A subsequent mapped-input diagnostic
run did reproduce a real cold-buffer stall and led to the correction below.

The final lifecycle run launched its command through a Kitty session entry with
`KITTY_PTY_BROKER_BYPASS=1`, injected Escape through the visible Kitty window,
and waited nine seconds. The app runner, game, capture, shared host, Weston,
PipeWire, sockets, and isolated session tree were all absent. The active user
session and earlier retained qualification window remained alive.

Raw evidence is retained under
`~/.local/gpu_terminal/kilix/state/gate-f-20260818-game5b75097-pass/`:
`capture-lease-ack.raw.log` SHA-256
`03b593f925b3454590286083c81732e2d5b5380ba8ba68f3ad1d0fce7474da78`,
`game-frame-work.raw.log`
`b96bfb0e2c6a3b062f8b83d5054f372254357802ab8ffa11b1347b136b6fe17d`,
`final3-apprun-input.raw.log`
`043c9355a8ecd2986b90d42a5caf01d7f2069ee100b7dab2d2a518ab2fb50a65`,
and `final3-orientation.png`
`669fd8b2a3fac56e38df76f255c0a5e093d17a79ed2af844db58e2208cbdebbc`.

## Corrected exact-final mapped-input qualification

Game revision `065c8f2`, SDK provider `e923833`, host revision `b4c4987`, and
nested Kitty revision `5943174` were rebuilt and exercised at 1280x720 and a
requested 60 Hz. The diagnostic run used mapped `C`, which rotates the camera
and necessarily dirties the production scene. Before the fix, the same-session
trace localized a 1.909942079-second cold wake to scene drawing; deeper tracing
placed 1.897631420 seconds in `kr3d_gl_frame_begin`/`glClear`, while request and
swap remained small. The nested Wayland/PipeWire EGL buffer queue had gone cold
because a static visible game stopped committing frames. The release game now
keeps visible nested presentation advancing through its bounded 60 Hz frame
pacer, while compositor suspension still disables rendering.

After more than six seconds of nominally idle presentation, mapped `C` was
injected at 1025614057862395 ns. Production frame 799 began at
1025614059121532 ns (**1.259137 ms** after injection), completed scene draw and
swap at 1025614059736031 ns (0.568806 ms draw, 0.039920 ms swap), and the first
corresponding completed DMA-BUF import ACK arrived at 1025614074025019 ns.
The corrected end-to-end injection-to-visible-import latency is therefore
**16.162624 ms**, within one 60 Hz period. A 300-frame steady window (frames
700--999) covered 4.982670497 seconds (**60.007982 Hz**) with nearest-rank
frame-work p95 **0.793985 ms**.

The final screenshot was visually inspected as upright, left-to-right, and
fully populated. The trace reached 2,000 produced frames with continuous
ready/lease/ACK progression. Escape was injected through the isolated window;
the corresponding app, compositor, capture, broker, and session processes were
absent afterward. Raw evidence is retained under
`~/.local/gpu_terminal/kilix/state/gate-f-20260818-game065c8f2-final/`:
`apprun-input.raw.log` SHA-256
`e71cb0ce641aa5c8075f255db70b4de1ceeeef60eba2853070dae921c0879bea`,
`capture-lease-ack.raw.log`
`267f826da5e82d8cc95679ca7d74f8eb6fd5b60b17770cc00ef4061b8864a96b`,
`game-frame-work.raw.log`
`be49f1ab29f1378ceefe97726f40f3fae230295176d0d82cee6bda455dc984ea`,
and `orientation.png`
`3ae4e591c61cb8b545e12d5df32e939b8bc5e34a63e756ac23d899c20fa03e8e`.

## Paired scalar/GL named-scene qualification

The release contact-sheet target now renders the named `aim` scene through
both production backends at 640x400 from the same seed-1337 rack, aim state,
HUD state, and authority identity `212313c9bd5b97eb`. The scalar artifact is
byte-pinned in `tests/scalar-goldens.sha256`; the GL artifact and its digest are
generated in the same target invocation. Both artifacts were visually reviewed
on the candidate derived from game revision `c9041a4`: the table, rack, cue,
aim line, called-pocket marker, and HUD are present and semantically aligned.
Backend-specific rasterization is expected, so pixel identity is not required.
