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
proves that mutating one cannot change the other's result. The reviewed Mesa
run for `63594c5` recorded submit p95 of 0.84 ms at 257x193. This is useful CPU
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
failure to sleep within the shot bound. The reviewed candidate result at
`a916587` is `property commands=10000 hash=2be5e550c9883237 status=ok`.

`tests/test_fuzz_smoke.c` runs bounded deterministic mutation and truncation
corpora through replay/save codecs, the physics profile parser, both canonical
rules/table manifest parsers, and
transactional CLI parsing. `tests/test_scenarios.c` loads nine versioned,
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

Input latency used the host's monotonic injection timestamp and the first
subsequent capture ACK, which is emitted only after Kitty completes the
DMA-BUF import/copy. The isolated `g` key press was injected at
1022127789340015 ns; ACK 120 completed at 1022127803810868 ns, for
**14.470853 ms injection-to-visible-import latency**. This is an end-to-end
completion measurement, not an FPS proxy.

Bounded raw evidence is retained under
`~/.local/gpu_terminal/kilix/state/gate-f-20260818-qualified-final/`:
`game-frame-work.raw.log` SHA-256 `4799f317771f382ab64d7308cd96051dcd5ed5cad64402b1362188d60651e993`,
`apprun-input.raw.log` `79c091b3024c579b3cf361a43cc7eb69c377a5a6918c918b1dc115ad7eb59672`,
`capture-lease-ack.raw.log` `da0b939b5979e1140c66b7192922c5ea0ce20658da4856a2e5f9b46c7c19a55f`,
and `orientation.png` `6ea439cba977a03135efaccebbfab11ca6c8e19b57e3732f55b0f5387d4246b0`.

## Exact-final hardware requalification blocker

An exact-final rerun on 2026-08-18 used game revision `5b75097`, SDK provider
`e923833`, host revision `b4c4987`, and nested Kitty revision `5943174`. The
game was rebuilt at that revision and launched twice through fresh source-Kitty
processes with matched private outer/child session roots, 1280x720 size, and a
requested 60 Hz capture rate. The active user session and the earlier retained
qualification window were not used or stopped.

Both attempts negotiated PipeWire format 8 at 1280x720 and entered streaming,
but did not produce a visible imported frame. The bounded trace on the second
attempt recorded three ready events, three leases, zero acknowledgements, and
three declines. Kitty diagnosed every decline as `stage=egl-context` with code
`0x3000`: the source X11 Kitty process had no current EGL context at import
time. Because no import ACK completed, orientation, sustained 60 Hz throughput,
frame-work p95, and input-to-visible ACK latency cannot truthfully be reported
for this exact revision set. The successful measurements in the preceding
section remain evidence for their stated older game/SDK revisions only.

Closing the source Kitty window did not unwind the detached PTY broker and its
application/capture tree within the nine-second audit. The exact qualification
tree was then terminated by its isolated process groups; the user session and
the retained earlier qualification process remained alive. Thus the exact-final
rerun also fails the exercised close/no-orphan requirement.

Raw evidence is retained under
`~/.local/gpu_terminal/kilix/state/gate-f-20260818-game5b75097/`:
`capture-lease-ack.raw.log` SHA-256
`3c1adb8748b0a5918e658b86999651a948d857610ca612fcd6b55ac485264e2a`,
`game-frame-work.raw.log`
`03f14f12cd9dfa410544965c660d0f7673d1bb2501af21ac976d6f96c66a92f8`,
`apprun-input-retry.raw.log`
`5cf0051fdd51adb6be3d4721ed8d4fa941f186dc250614730a66f32cb331556b`,
and `weston.log`
`59b0930c1c8a888d3927be7b5abdc6d8b3fedfcb4f69d33250dbfb5c81559ab2`.

## Paired scalar/GL named-scene qualification

The release contact-sheet target now renders the named `aim` scene through
both production backends at 640x400 from the same seed-1337 rack, aim state,
HUD state, and authority identity `212313c9bd5b97eb`. The scalar artifact is
byte-pinned in `tests/scalar-goldens.sha256`; the GL artifact and its digest are
generated in the same target invocation. Both artifacts were visually reviewed
on the candidate derived from game revision `c9041a4`: the table, rack, cue,
aim line, called-pocket marker, and HUD are present and semantically aligned.
Backend-specific rasterization is expected, so pixel identity is not required.
