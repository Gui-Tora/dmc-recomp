# dmc-recomp

Experimental static recompilation of *Devil May Cry* (2001) for PlayStation 2
to native PC, using [PS2Recomp](https://github.com/ran-j/PS2Recomp).

**Target**: PAL Europe, `SLES_503.58`, version 1.02.

**Status**: work in progress. This is a reverse-engineering / bring-up
project, **NOT PLAYABLE** — not a playable port.

### Current status (4 December 2026)

- **Runtime**: PS2Recomp pinned in `upstream.lock.json` plus **42 reproducible
  patches** (`patches/`, rebuilt deterministically by
  `scripts/pipeline.py bootstrap`).
- **Boot and menus**: cold boot, memory-card and language screens, title
  screen and main menu work; NEW GAME starts the opening movies.
- **Movies (PSS)**: the opening/attract movies play with recognizable video
  at about real-time speed (≈50 fields/s on PAL) and, with the optional
  settings below, **with audio** (PSS audio through the SPU2 ADMA path,
  patch 40). The demo movie's PCM matches a reference extracted from the
  disc byte for byte. Some frames still show visual errors (for example a
  few corrupted frames when the opening movie starts).
- **Gameplay**: from a **development checkpoint** of the first castle area,
  Dante is visible and **responds to movement** (walks and runs with the
  stick); the in-game status/pause menu opens and closes. Combat and other actions
  have not been validated, there are visible graphical errors, and the game
  is **not playable**. One long run did reach the castle from NEW GAME
  (GAMEPLAY_002), but it took about 49 minutes of wall-clock time; there is
  **no smooth session from NEW GAME to gameplay**.
- **Audio**: cutscene voice (XAG, reconstructed `TSNDDRVM.IRX` HLE) and movie
  audio (PSS) are audible. **Gameplay music and sound effects are still
  incomplete** (menus and the castle are silent).
- **Performance** (PERF_005, measured with 42 patches): far from real time
  in 3D scenes — about **5–7 fields/s** with the default synchronous GS and
  **7–11 fields/s** with the optional asynchronous GS, against 50 fields/s
  for PAL. Movies run at full speed. The limit is the CPU: the **software
  GS rasterizer** (≈90–125 ms per field) and **VU1** (≈50–95 ms per field);
  the recompiled EE code is 1–2 % of the time and the GPU is almost idle.
  See [`analysis/notes/PERF_004_PROGRESS.md`](analysis/notes/PERF_004_PROGRESS.md)
  and the PERF_005 report (local, `analysis/local/`).
- **Timing/scheduler**: optional **PAL video profile** — the EE scheduler
  can run VBlanks at the 50 Hz field rate the game declares (patch 42), and
  checkpoints keep that video mode (SCHED v2). An optional bound on the
  wall-clock debt of the VBlank chain (patch 41) removes the catch-up bursts
  after slow scenes. Both are opt-in; without them the runtime keeps the
  historical 60 Hz behaviour.

Optional runtime settings used for the current tests (all off by default):

| Variable | Effect |
|---|---|
| `PS2X_SCHED_VIDEO_PROFILE=auto` | 50 Hz VBlanks when the game declares PAL (patch 42) |
| `PS2X_SCHED_VBLANK_HZ=50` | force 50 Hz (needed with older checkpoints, which do not store the video mode) |
| `PS2X_SCHED_MAX_HOST_LAG_MS=50` | bound the VBlank wall-clock debt (patch 41) |
| `PS2X_IOP_HEAP_ALIAS=0x00020000:0x00080000` and `PS2X_SD_ADMA=1` | PSS movie audio (patch 40) |
| `DMC_GS_ASYNC=1` | run the software GS on its own thread (patch 36, experimental) |

Do not read any of the above as "playable", "complete", "ported", or
"remastered" — none of that is true yet.

### Experimental GPU GS backend (branch `experiment/gs-vulkan-spike` only)

An **experimental, opt-in** GS backend renders on the GPU with
[paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs) (Vulkan,
LGPL-3.0-or-later; fetched at a pinned commit by
`scripts/fetch_parallel_gs.py`, never vendored). It lives on the
experimental branch, not on `master`, and is off unless built with
`-DDMC_ENABLE_PGS=ON` and started with `DMC_GS_BACKEND=pgs`; the software GS
stays the default and the fallback.

In the first tests (PERF_012, two development-checkpoint scenes, one
laptop with an RTX 4060) it showed the real game image and roughly doubled
the field rate (office 6.7 → 13.4 fields/s, castle 5.3–5.7 → 10.1–12.0),
which is still far from the 50 fields/s of PAL. The limit is now VU1 on
the CPU. It is **not stable**: the window image has frozen in two runs so
far while the game kept running, checkpoints cannot be saved in GPU mode, menus/movies/loading are not
validated, and several GS operations are only counted, not implemented.
Status, architecture, build steps and open problems:
[`analysis/notes/GPU_GS_MIGRATION_STATUS.md`](analysis/notes/GPU_GS_MIGRATION_STATUS.md).

## Development Footage

Development captures of the build of 4 December 2026 (see the release notes
for what each clip shows and how it was recorded). Gameplay footage comes
from a development checkpoint, not from a continuous session started with
NEW GAME:
<https://github.com/Gui-Tora/dmc-recomp/releases/tag/footage-2026-12-04>

## Status history (before December 2026)

The list below records earlier milestones in the order they were reached.
Items marked *(historical)* no longer describe the current state; see
"Current status" above.

- BLOCKER_001 (entry point / function-boundary corruption): **RESOLVED**
- BLOCKER_002 (missing CD-read IOP service): **RESOLVED**
- BLOCKER_003 (movie/PSS CD streaming transport): **RESOLVED**
- BLOCKER_004 (PSS movie data reaches the EE but produces no visible
  video): **OPEN** in its tracking note; movie playback was reported
  visually stable at the known-good checkpoint
  (`analysis/notes/BLOCKER_004_PRE_PERF_KNOWN_GOOD_CHECKPOINT.md`)
- Real interactive boot reached
- DualSense/gamepad input works well enough to navigate in-game menus
- Title screen reached
- Rendering is still incomplete/corrupted
- *(historical, GAMEPLAY_001L — superseded: Dante is now visible and moves
  in the castle, see "Current status")* Later game states (gameplay,
  missions) are not yet functional. Past
  NEW GAME, the intro movie (`0x232`) plays to completion and the
  real-time office cutscene that follows runs to its end. Since
  GAMEPLAY_001L the IPU movie-texture path (`sceDmaRecvI`) no longer aborts:
  one authorized run continued past movie `0x231` into the next 3D scene,
  where the in-game status menu opens, but no character is visible and the
  scene does not respond to movement. In the office, the characters and
  most of the geometry are now drawn (Trish included), after fixes to the
  VIF1 DMA chain walk, VU0 math helpers and VIF `UNPACK V4-5` (skinning
  weights). A first playable frame has **not** been demonstrated; see
  [`analysis/notes/GAMEPLAY_CURRENT_STATUS.md`](analysis/notes/GAMEPLAY_CURRENT_STATUS.md)
- First audible game audio: the cutscene's streamed voice/audio track
  (XAG, through a reconstructed HLE of the game's `TSNDDRVM.IRX` sound
  driver). *(historical: movie audio now plays — patch 40; sound effects and
  background music are still silent)* It plays at real-time speed and is not yet synchronized with the
  (much slower) emulated picture; sound effects, background music and movie
  audio are still silent
- *(historical, before patches 36–42 and PERF_005 — see "Current status"
  for current figures)* Performance is very low (far from real time): about 3–5 VSync/s
  (vs. 50 on PAL; 5.1 measured in the office on a clean Release build) even with the
  optional compiled VU1 programs (GAMEPLAY_001K, generated locally, see
  "Optional: compiled VU1 programs"). The 12.5 VSync/s measured in
  GAMEPLAY_001K predates GAMEPLAY_001L: back then the runtime silently
  dropped most of each frame's VIF1 DMA chain (characters were not drawn);
  now the full chain reaches VU1 and the GS
- *(state at VISUAL_001, not re-audited since)* Known visual defects: dark foreground figures still to be compared with
  the original, and 15 VU0 helper functions still replaced by diagnostic
  `ret0` stand-ins. The horizontal band and the green strip of the
  letterboxed presentation are fixed (VISUAL_001, patches 26–27); the
  picture is now 512×448 but is shown at its buffer aspect, not stretched
  to 4:3
- Checkpoints saved before patches 26–27 keep the old display setup and
  look worse with the new presentation; use one created after a cold boot
  with them (see `analysis/notes/VISUAL_001_LETTERBOX_BAND.md`)
- Movie/PSS frames now render as recognizable, legible imagery (logo
  text, fire/smoke animation) after a GS double-buffer display
  environment fix, but playback is not yet fully correct (see
  BLOCKER_004)

## This repository does not include game data

This repository does not include game data, the original executable, BIOS,
disc image, or other copyrighted game assets. You must provide your own
legally obtained copy of the game.

The following are never distributed here and are excluded from Git:

- `original/` — your own ELF, `SYSTEM.CNF`, memory cards
- generated recompilation output (`recomp/generated/`)
- local builds (`build/`)
- runtime logs, RAM dumps, PCSX2 captures (`logs/`, `analysis/local/`)

## Reproducibility

- The PS2Recomp upstream commit is pinned in `upstream.lock.json`.
- Project-specific changes to that upstream live as reviewable patches in
  `patches/`, not as a fork.
- `scripts/pipeline.py bootstrap` deterministically reconstructs the patched
  vendor checkout (clone the pinned commit, apply the patchset, verify the
  result) — no manual steps.
- The current baseline derives function boundaries directly from the ELF's
  own `.symtab` ("symtab-first"), not from a Ghidra CSV export. See
  `analysis/notes/SYMTAB_BASELINE_PROMOTION.md`.
- Generated C++ (`recomp/generated/`) is intentionally **not** versioned —
  it is produced locally from your own ELF and is fully reproducible from
  it.
- You provide your own ELF/disc image; `scripts/pipeline.py` drives the
  rest of the workflow (`bootstrap` → `tools` → `identify` → `prepare` →
  `generate` → `build` → `run`).

Full setup instructions: [`AGENTS.md`](AGENTS.md) and
[`analysis/UPSTREAM.md`](analysis/UPSTREAM.md).

## Development workflow

This project is developed with an AI-assisted workflow across several
different roles, kept deliberately separate so that no single actor both
implements and grades its own work.

**ChatGPT** — coordinates the investigation: helps structure
reverse-engineering strategy, connects evidence across experiments, designs
validation steps, reviews other agents' results critically, and identifies
what is still missing before a blocker can be considered closed.

**Claude (Sonnet)** — the operational agent working directly inside the
repository: reads and modifies code, implements instrumentation and fixes,
drives bootstrap/build/pipeline, runs experiments, analyzes runtime logs,
updates technical documentation, and creates local Git checkpoints.

**Astra** — an independent, high-depth investigator that runs its own
runtime experiments (autonomous boot/input loops, RAM/buffer diagnostics)
separate from the implementation session, and reconstructs causal chains
from that first-hand evidence rather than from prior write-ups.

**Fable** — an independent adversarial auditor. Deliberately separated from
both implementation and Astra's own investigation; its job is to try to
falsify prior conclusions (Claude's or Astra's), re-derive causal chains
from primary sources, and distinguish demonstrated fact from strongly
supported conclusion, from inference, from open hypothesis. Looks
specifically for overclaims, contradictions, and missing validation before a
major blocker is signed off.

**PCSX2** is used as the reference/oracle for original game behavior — its
debugger, registers, breakpoints, and RAM dumps let us compare original
execution against the recompiled build.

The investigative loop:

1. Reproduce a blocker.
2. Isolate the first meaningful divergence.
3. Define what evidence would actually settle it.
4. Claude instruments, implements, and tests.
5. Compare against PCSX2 where original behavior is needed.
6. Astra and/or Fable independently audit significant blockers or findings.
7. Incorporate audit corrections.
8. Revalidate.
9. Git checkpoint.
10. Only then move to the next blocker.

A blocker is not considered closed merely because a fix appears to work. It
is closed after causal evidence, runtime validation, and — for significant
blockers — an independent audit.

AI output is not itself evidence. Primary evidence always comes from the
original machine code / ELF, observed runtime behavior, PCSX2, RAM/register
dumps, logs, hashes, and reproducible experiments. The AI tools help
organize, implement, and audit that investigation — they don't replace it.

## Technical history

This section keeps the detailed explanation of each blocker as it was
investigated. It is a record of how the project got here; the current state
is summarised in "Current status" at the top.

**BLOCKER_001** — entry point / function-boundary corruption, resolved by
switching to a symtab-derived baseline instead of Ghidra's CSV export. See
[`analysis/notes/BLOCKER_001_entry_di_gap.md`](analysis/notes/BLOCKER_001_entry_di_gap.md).

**BLOCKER_002** — the game registers a real SIF RPC service for CD reads
(`sid=0x12345678`) that had no HLE implementation, so requested resources
never arrived; the read cursor (`Print_message`) then advanced without
bound and eventually corrupted a jump table. Fixed with a minimal HLE read
service (`CdModuleService`: `fno=2`, `mode=1`, 16-byte-aligned sizes). The
fix and its closing validation were independently audited (see
`analysis/notes/BLOCKER_002_ASTRA_AUDIT.md`) before being marked resolved.
Full causal chain, evidence, and hash-verified validation:
[`analysis/notes/BLOCKER_002_indirect_jump_top_of_ram.md`](analysis/notes/BLOCKER_002_indirect_jump_top_of_ram.md).

**BLOCKER_003** — movie/PSS CD streaming transport. The CDMODULE.IRX RPCs
used to start, chunk-transfer, and end movie playback (`fno=9/0xA/0xC/0xD`)
had no HLE implementation; fixed with an HLE movie/PSS streaming service
that feeds the CD-transport layer used by MPEG demuxing. Scope: CD/IOP
transport only — see
[`analysis/notes/BLOCKER_003_cdmodule_movie_streaming.md`](analysis/notes/BLOCKER_003_cdmodule_movie_streaming.md).

**BLOCKER_004** — PSS movie data reaches the EE but produces no visible
video. **Open.** Validated so far:

- FFmpeg-backed video decode is active and receiving real PSS video bytes.
- PSS transport/demux reaches the MPEG HLE pipeline.
- The runtime guest heap/arena and async callback-stack allocation
  (previously colliding with the game's own heap) were separated and
  hardened.
- The EE scheduler's batch ordering for queued guest invocations
  (`queueInvocation`) was corrected: batches were being drained in FIFO
  order into a per-thread stack that executes LIFO, silently reversing
  every batch (MPEG demux callbacks, IRQ handler groups, VBlank
  callback/IRQ ordering). After the fix, the guest video buffer (`viBuf`)
  matches the expected MPEG video elementary stream **byte-for-byte**,
  validated in 3/3 independent runs.
- The next contractual divergence currently identified within the audited
  segment is `sceMpegInit` ownership: the original resets IPU/DMA hardware
  on init but does not destroy the guest-side MPEG software session; the
  current HLE over-resets MPEG callbacks, configuration, and accepted-input
  ownership on every init.
- An opt-in, four-mode experiment (not a production fix) established which
  host state continuity the *current* HLE architecture actually needs to
  cross that boundary: ownership/config continuity alone is insufficient;
  preserving the already-decoded output queue bridges exactly the frames
  already queued and no more; sustained post-init decoding additionally
  requires the live FFmpeg decoder object to survive. None of this implies
  original hardware preserves an equivalent decoder state — it only
  characterizes what RECOMP's current architecture requires.
- With that experiment, RECOMP renders recognizable game UI for the first
  time (the multi-language content warning screen) — confirmed by
  automated, owned-window screenshots, not just a single manual capture.
  Apparent per-run language differences turned out to be the same fixed
  two-page warning sequence sampled at different moments, not
  nondeterministic language selection.
- This is the first contractual divergence demonstrated *within the
  segment audited so far*, not a claim that it is the absolute first
  divergence since cold boot.
- A follow-up design replaces the preserved-decoder experiment with a
  fresh post-init FFmpeg decoder fed synchronously from the surviving
  guest `viBuf` elementary stream. An independent adversarial audit
  found this first version deadlocked deterministically after ~520 KiB
  because no guest-visible consumption of the ring ever existed; a
  follow-up fix mirrors that consumption back into the guest's own ring
  bookkeeping and gives the synchronous path sole ownership of the host
  decoder. Validated 3/3 with the same executable: the old ~517 KB /
  10-picture ceiling is broken by roughly 25x (hundreds of sustained
  `sceMpegGetPicture` successes per run), the ring recirculates past its
  own capacity, and — for the first time in this investigation —
  recognizable decoded MPEG/PSS imagery (a fire/flame animation) renders
  on screen, reproducibly across independent runs.
- The guest-visible MPEG-to-presentation contract was then traced end to
  end. `sceMpegGetPicture`'s return value (`v0`) does differ from what has
  been observed on original hardware, but the game's only caller branches
  on "negative vs non-negative", so that mismatch is not causal for the
  missing video. Tracing further identified real game code
  (`Movie_loadimage`) that constructs and repeatedly triggers a genuine
  GIF DMA presentation chain — not, as first suspected, something
  IOP/SIF-related. Forty captured real DMA triggers all reference the
  exact same freshly-decoded image buffer `sceMpegGetPicture` writes:
  the chain's data bands cover exactly 512×448×4 bytes starting at that
  buffer's address, byte-for-byte. Within this validated scope, the MPEG
  guest contract — decode, `GetPicture`, and the guest's own GIF DMA
  submission — is consistent; any remaining visual corruption is now
  understood to sit at or after the guest→runtime GIF/GS hardware
  boundary (exact pixel-format/layout semantics not yet audited), not in
  MPEG decode or transport.
- That guest→runtime GS boundary was then audited directly (an
  independent causal baseline, reconciled against live measurements
  taken on original PCSX2 hardware). The first EN1/"display circuit 1"
  theory for the divergence was checked against those live measurements
  and explicitly retracted — original hardware also runs with circuit 1
  disabled during movie playback. The real divergence was isolated to
  the guest-side double-buffer display environment construction
  (`sceGsSetDefDBuffDc`, an HLE SDK stub): its `disp[0]` slot was
  initialized with the Z-buffer address instead of the literal `0` used
  correctly for `disp[1]`, traced and confirmed via exact numeric
  reproduction of the original Z-buffer-address formula plus a
  guest-code symmetry argument. A single-line fix was implemented,
  validated 3/3 (identical executable hash, byte-exact guest-environment
  match against the original's live-measured values in all three runs),
  and shows a dramatic, reproducible visual improvement: legible cursive
  logo text and coherent fire/smoke animation frames replace the
  previous narrow banded/ghosted fragments — the first time this
  project has rendered recognizable movie imagery beyond a single
  warning-screen UI. A separate, already-identified `PMODE.AMOD` bit
  mismatch was deliberately left unfixed in this change to isolate its
  effect, and remains open. That fix also left an unexplained pattern
  where several post-fix frames only populated the upper ~58% of the
  frame (rows 0-255), black below.
- That remaining half-frame pattern was then traced dynamically, first
  through a launch-environment mistake in the diagnostic harness itself
  (a required env var was never set, invalidating an initial attempt;
  identified and corrected), then successfully: the decoded frame and
  its copy in the guest movie buffer are always complete, but the GS
  VRAM framebuffer used for one of the two display buffers (`FBP=0xA0`)
  systematically lost its lower rows (256-447) between upload and
  presentation. An independent adversarial audit found the exact
  mechanism: the same HLE stub responsible for the earlier display-buffer
  fix also seeded the *draw*-environment framebuffer for that slot with
  the Z-buffer address instead of literal `0` — a second instance of the
  same bug class. Because of how the GS addresses VRAM pages, that wrong
  draw target physically aliased exactly the missing rows, so the game's
  own per-frame opaque black fade/UI sprite was silently overwriting them
  right after the movie upload, every time that buffer was displayed. A
  second single-line fix (this time to the draw-environment
  initialization, leaving the earlier display-environment fix and the
  Z-buffer value itself untouched) was validated 3/3: zero real draw
  calls now target the wrong framebuffer, the systematic lower-row
  blackout is gone, and the double-buffer display selection from the
  first fix remains intact. Visible movie/PSS playback is therefore
  further improved but still not fully correct — a separate, already
  deterministic late-stream MPEG decode corruption (starting around
  picture 43 of a scene) remains open and unrelated to either of these
  two presentation-environment fixes.
- The same HLE stub (`sceGsSetDefDBuffDc`) was still missing one piece:
  static disassembly of the original ELF recovered a conditional tail in
  the real SDK function (never reached by the two fixes above, which only
  covered the four preceding helper calls) that patches the *second*
  display buffer's `dispfb`/draw-`FRAME` fields to the real "second
  framebuffer" address whenever the game's fixed interlace/field-mode
  parameters meet a specific condition — true for every frame DMC renders.
  A live PCSX2 EE-debugger measurement (performed manually against the
  exact breakpoints and addresses this project's own investigation had
  already derived) confirmed the recovered tail byte-for-byte. Implementing
  it — expressed purely in terms of the Z-buffer address and the same
  fixed GS parameters the runtime already tracks, not a DMC-specific
  special case — was validated 3/3 plus one additional run against the
  clean production binary: byte-exact guest-environment match in all four
  runs, zero draws targeting either the old broken framebuffer or the
  SDK's unpatched pre-`Main_init` value, zero systematic corruption in
  either half of the movie framebuffer across 164 raw-VRAM samples, and
  the Memory Card / Language Select / warning-screen UI all fully legible.
  A `PMODE.AMOD` bit mismatch remains deliberately unfixed, and the
  project remains **not playable**: the deterministic late-stream MPEG
  decode corruption noted above is independent of this presentation-layer
  fix chain and still blocks full playback.

Full history: [`analysis/notes/BLOCKER_004_pss_video_output.md`](analysis/notes/BLOCKER_004_pss_video_output.md)
(canonical, cumulative) and the independent audits/experiments referenced
from it (`BLOCKER_004_ASTRA_P311_OVERNIGHT.md`,
`BLOCKER_004_FABLE_P3111_CAUSAL_AUDIT.md`,
`BLOCKER_004_P312_SCHEDULER_BATCH_ORDER.md`,
`BLOCKER_004_P313_SCEMPEGINIT_OWNERSHIP_MATRIX.md`,
`BLOCKER_004_P3131_VISUAL_LANGUAGE_TRACE.md`,
`BLOCKER_004_P314_SYNCHRONOUS_GUEST_ES_REDECODE.md`,
`BLOCKER_004_P3141_FABLE_SYNC_MPEG_AUDIT.md`,
`BLOCKER_004_P3142_VIBUF_CONSUMPTION_AND_OWNERSHIP.md`,
`BLOCKER_004_P315_GETPICTURE_PRESENTATION_CONTRACT.md`,
`BLOCKER_004_P3151_GUEST_PRESENTATION_TRACE.md`,
`BLOCKER_004_P3152_MOVIE_TAG_CHAIN_IMAGEADDR_DATAFLOW.md`,
`BLOCKER_004_P40_FABLE_GS_PRESENTATION_CAUSAL_BASELINE.md`,
`BLOCKER_004_P401_MOVIE_DISPLAY_ENV_RECONCILIATION.md`,
`BLOCKER_004_P402_SCEGSSETDEFDBUFFDC_ROOT_CAUSE.md`,
`BLOCKER_004_P41_SCEGSSETDEFDBUFFDC_DISPFB0_ZERO_FIX.md`,
`BLOCKER_004_P41F_DISPFB0_FIX_AND_RESIDUAL_FLICKER_AUDIT.md`,
`BLOCKER_004_P411_MOVIE_FRAME_COMPLETENESS_BOUNDARY_TRACE.md`,
`BLOCKER_004_P411R_P314_BASELINE_REPRODUCIBILITY.md`,
`BLOCKER_004_P411B_MOVIE_FRAME_COMPLETENESS_BOUNDARY_TRACE_RETRY.md`,
`BLOCKER_004_P412_FABLE_FBPA0_PARTIAL_UPLOAD_ROOT_CAUSE_AUDIT.md`,
`BLOCKER_004_P413_SCEGSSETDEFDBUFFDC_DRAWENV_FRAME_FIX.md`,
`BLOCKER_004_P414_FABLE_CLEAN_PRE_PSS_BLACK_SCREEN_ROOT_CAUSE.md`,
`BLOCKER_004_P415_SCEGSSETDEFDBUFFDC_DRAWENV_SECOND_BUFFER_FIX.md`,
`BLOCKER_004_P416_FABLE_ORIGINAL_SCEGSSETDEFDBUFFDC_DRAWENV_ORACLE.md`,
`BLOCKER_004_P417_PRE_PSS_SINGLE_BUFFER_PRESENTATION_COHERENCE.md`,
`BLOCKER_004_P418_ASTRA_VISUAL_REGRESSION_TIMELINE_COMPARATIVE_AUDIT.md`,
`BLOCKER_004_P419_ASTRA_ORIGINAL_UI_DBUFF_CONDITIONAL_TAIL_ORACLE.md`,
`BLOCKER_004_P419_ADDENDUM_MANUAL_ORACLE_COMPLETION.md`,
`BLOCKER_004_P410_SCEGSSETDEFDBUFFDC_CONDITIONAL_TAIL_PARITY_FIX.md`,
`BLOCKER_004_P42_FABLE_MPEG_ES_RING_RECIRCULATION_ROOT_CAUSE.md`,
`BLOCKER_004_P421_MPEG_DEMUX_VIBUF_BACKPRESSURE_FIX.md`,
`BLOCKER_004_P422_VIBUF_BLOCK_BYTE_ACCOUNTING_ROOT_CAUSE.md`).

**GAMEPLAY_001J** — after the intro movie the office cutscene stayed on an
identical frame. Two causes were found and fixed: VU0 `vf0` was zero in
guest threads (it is hard-wired to `(0,0,0,1)`; patch
`GAMEPLAY_001J_vu0_vf0_hardwired.patch`), and the cutscene script waited
forever for the XAG voice channel of the game's sound driver
(`TSNDDRVM.IRX`), which had no HLE for this game. The driver's command queue
and XAG stream state machine were reconstructed from the IRX itself
(`GAMEPLAY_001J_tsnddrvm_xag_service.patch`): the cutscene's event script
now advances (it reached its end in one long Release run) and its voice
track is audible. A small checkpoint tooling patch
(`GAMEPLAY_001J_checkpoint_save_path_and_trigger.patch`) makes the F9 save
path configurable and never overwrites. Details, measurements (including a
CPU profile at that time, *historical*: ~83% of the game thread in the VU1
interpreter, before the compiled VU1 programs and the later GS/VU1 work) and the
retractions made along the way:
[`analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md`](analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md).

Known limitations recorded at GAMEPLAY_001J (items marked *historical* have
since been addressed):

- `CdModuleService` handles `mode=1`, `mode&2` and `mode&8` (patch
  `GAMEPLAY_001D_001G_cdmodule_mode2_sound_abi2.patch`); IOP/SPU sound
  effects are modelled as data only. The `TSNDDRVM` service models only the
  XAG stream channels (state, CD stream, audible output); sound effects,
  BGM and the other driver queries are not implemented yet. *(Still true for
  sound effects and BGM; movie audio was added later, patch 40.)*
- *(historical, fixed in GAMEPLAY_001L)* The scene after the intro uses
  hardware IPU movie textures (`Movie_texture` → `sceDmaRecvI`), which the
  runtime did not emulate.
- Rendering is incomplete/corrupted past the title screen. *(Still partly
  true: 3D scenes render, with visible errors.)*
- *(historical)* The boot flow after the title screen was still under
  investigation; it now reaches the menus, the movies, the office scene and
  — through a development checkpoint — the castle.

## Releases

Releases are **source-only** pre-releases. They never contain the game, its
executable, recompiled game code, binaries built from it, checkpoints or any
other material derived from the game: you build everything locally from your
own legally obtained copy. `v0.1.0-alpha` is **NOT PLAYABLE** — see
[`CHANGELOG.md`](CHANGELOG.md).

`footage-2026-12-04` is a footage release (development captures, see
"Development Footage"), not a playable build.

## Build

Windows, Python 3.11+, Git, Visual Studio 2022 (C++ x64/Windows SDK), CMake
≥ 3.21. See [`AGENTS.md`](AGENTS.md) for the full workflow, coding/evidence
conventions, and `scripts/pipeline.py` usage.

```powershell
python scripts/pipeline.py bootstrap
python scripts/pipeline.py tools
python scripts/pipeline.py identify original/YOUR_ELF_NAME
```

**FFmpeg.** MPEG/PSS movie video is decoded with FFmpeg. On Windows, CMake downloads a pinned
prebuilt FFmpeg (`ps2xRuntime/CMakeLists.txt`, tag `n7.1-241205`) when `PS2X_ENABLE_FFMPEG=ON`.
The root `CMakeLists.txt` of this repository seeds the option as `OFF`, so pass it explicitly:

- `-DPS2X_ENABLE_FFMPEG=ON`: the validated configuration; movies have video.
- `-DPS2X_ENABLE_FFMPEG=OFF`: no download; the runtime and its tests build (patch 25 fixed a
  compile error in this mode), but movies have no video. Useful without network access or for
  runtime-only work.

With `scripts/pipeline.py`, choose the mode explicitly (the option is always passed to CMake and
recorded in `analysis/local/built.json`):

```powershell
python scripts/pipeline.py build                # same as --ffmpeg on (validated configuration)
python scripts/pipeline.py build --ffmpeg off   # no FFmpeg download; movies without video
```

With `--ffmpeg on` the pipeline first checks that the pinned prebuilt is already in the build
directory or can be downloaded. If not, it stops with a diagnostic instead of failing later in the
build. No other pipeline command changes.

Manual CMake commands. These are the exact options used for the GAMEPLAY_001L from-scratch
validation (Release, 0 errors):

```powershell
# game (generated sources in <generated-dir>)
cmake -S . -B <build-dir> -G "Visual Studio 17 2022" -A x64 `
      -DDMC_GENERATED_DIR=<generated-dir> -DDMC_MSVC_MP_JOBS=4 -DPS2X_ENABLE_FFMPEG=ON
cmake --build <build-dir> --config Release --target ps2EntryRunner --parallel 1 -- `
      /p:UseMultiToolTask=true /p:CL_MPCount=4

# runtime/recompiler tests
cmake -S vendor/PS2Recomp -B <tests-dir> -G "Visual Studio 17 2022" -A x64 `
      -DPS2X_BUILD_TEST=ON -DPS2X_BUILD_STUDIO=OFF -DPS2X_ENABLE_FFMPEG=ON `
      -DPS2X_ENABLE_RUNTIME_LOGS=OFF -DPS2X_ENABLE_SCCACHE=OFF
cmake --build <tests-dir> --config Release --target ps2x_tests --parallel 4
```

Runtime and tests were also validated with `-DPS2X_ENABLE_FFMPEG=OFF`: 0 errors, and the same 25
pre-existing `ps2x_tests` failures as with FFmpeg on.

Use short build directories (for example `C:/b/game`): deep paths can exceed the Windows path
limit while CMake fetches third-party submodules (seen with `toml11`).

### Optional: compiled VU1 programs

The VU1 microprograms of the post-intro scene can be compiled ahead of time
(GAMEPLAY_001K). The generated C++ derives from the game, so it is never
distributed: generate it locally from your own `SLES_503.58`, then rebuild.

```powershell
python tools/vu1_replay/make_vu1c.py   # verifies the ELF, writes recomp/vu1c/ (ignored by Git)
```

At run time `PS2X_VU1_NATIVE=native` uses them (falling back to the
interpreter when needed) and `PS2X_VU1_NATIVE=verify` compares them with the
interpreter call by call. Unset, the game uses the interpreter as before;
without `recomp/vu1c/` the build is unchanged. Details:
[`tools/vu1_replay/README.md`](tools/vu1_replay/README.md).

## License

Original code in this repository is licensed under the GNU General Public
License v3.0 only (GPL-3.0-only).

PS2Recomp and other third-party components remain subject to their respective
licenses.

Devil May Cry, its executable, game data, assets, trademarks and other
copyrighted material are not distributed by this repository and remain the
property of their respective rights holders.
