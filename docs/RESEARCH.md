# Research guide

The investigation is recorded in [`analysis/notes/`](../analysis/notes/), mostly in Spanish. This page explains where to
start. The complete list, in chronological order, is the
[research index](../analysis/notes/RESEARCH_INDEX.md).

## How to read the notes

- **A note describes the moment it was written.** For the current state use the [README](../README.md) and
  [KNOWN_ISSUES.md](KNOWN_ISSUES.md).
- **Corrections are added, not hidden.** A note may contain a hypothesis that it later refutes; read to the end.
- **Labels:** HECHO (fact), INFERENCIA (inference), HIPÓTESIS (hypothesis), UNKNOWN, RETRACTADO (retracted).
- **Some evidence is not published**: logs, captures, checkpoints and reports that contain game data or private
  details. Notes that cite such files cannot be checked against them from this repository.

## By topic

| Topic | Result | Start here |
|---|---|---|
| Function boundaries | The executable's symbol table replaced boundaries exported from Ghidra | [SYMTAB_BASELINE_PROMOTION](../analysis/notes/SYMTAB_BASELINE_PROMOTION.md) |
| Startup loop (BLOCKER_001) | A gap between functions, resolved by the symbol table | [BLOCKER_001](../analysis/notes/BLOCKER_001_entry_di_gap.md) |
| Resource loading (BLOCKER_002) | A missing disc service corrupted memory much later | [BLOCKER_002](../analysis/notes/BLOCKER_002_indirect_jump_top_of_ram.md), [audit](../analysis/notes/BLOCKER_002_ASTRA_AUDIT.md) |
| Movie streaming (BLOCKER_003) | Streaming requests implemented | [BLOCKER_003](../analysis/notes/BLOCKER_003_cdmodule_movie_streaming.md) |
| Movie video (BLOCKER_004) | See [below](#a-longer-example-movie-video) | [BLOCKER_004](../analysis/notes/BLOCKER_004_pss_video_output.md) |
| Checkpoints | Format, safe points and compatibility | [DEVSTATE_002](../analysis/notes/DEVSTATE_002_CHECKPOINT_SERIALIZATION_DESIGN.md), [DEVSTATE_003D](../analysis/notes/DEVSTATE_003D_CHECKPOINT_COMPATIBILITY_ID.md) |
| Black 3D scene | VU0 register `vf0` must always read (0, 0, 0, 1) | [GAMEPLAY_001J](../analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md) |
| Cutscene that never advanced | The script waited for a voice channel; the driver was reconstructed from its IRX | [GAMEPLAY_001J](../analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md) |
| Missing characters | DMA chains were cut short and skinning weights were unpacked at an eighth of their value | [GAMEPLAY_001L](../analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md) |
| Falling through the floor after a jump | VU0 did not update its MAC flags | [GAMEPLAY_003](../analysis/notes/GAMEPLAY_003_JUMP_COLLISION_DIAGNOSIS.md) |
| First controllable character | Reached, with a limited definition | [GAMEPLAY_002](../analysis/notes/GAMEPLAY_002_FIRST_PLAYABLE_DIAGNOSIS.md) |
| Orange wedges on the face | Wrong translation of `PROT3W` and `LWU`, not a GS fault | [PERF_003](../analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md) §24–27 |
| Bright dots in the sky | Shared triangle edges were drawn twice | [VISUAL_010](../analysis/notes/VISUAL_010_GS_TRIANGLE_COVERAGE.md) |
| Letterbox band | Display registers and both display circuits | [VISUAL_001](../analysis/notes/VISUAL_001_LETTERBOX_BAND.md) |
| Asynchronous GS | Bounded queue; no mandatory synchronisation observed in the windows measured | [PERF_004_PROGRESS](../analysis/notes/PERF_004_PROGRESS.md) |
| Movie sound | Buffer accounting and clock; the PCM of the demo movie matches a reference taken from the disc byte for byte | [AUDIO_002-5](../analysis/notes/AUDIO_002_5_PSS_ADMA.md) |
| Silent footsteps | Cause located, not fixed | [AUDIO_002](../analysis/notes/AUDIO_002_SDRGETSTATE_PORT_STATES.md) |
| PAL timing | 60 Hz schedule used for a 50 Hz game | [SCHED_PAL](../analysis/notes/SCHED_PAL_VIDEO_PROFILE.md) |
| Status menu resources | The disc module rejected some plain copies and reported an old size | [CDMODULE_001](../analysis/notes/CDMODULE_001_ITEM_RESOURCE_LOADING.md) |
| Menu pictures without colour | An image address was multiplied by 8 | [VISUAL_011](../analysis/notes/VISUAL_011_GS_IMAGE_BLOCK_ADDRESS.md) |
| Overexposed characters | A scale of zero was replaced by an unrelated register | [VISUAL_012A](../analysis/notes/VISUAL_012A_VU0_SCALEVECTOR_LIGHTING.md) |
| Missing fire, smoke and dust | The VU0 random register never delivered its value | [VISUAL_012B](../analysis/notes/VISUAL_012B_VU0_R_REGISTER.md) |
| VU1 | Separate document set | [Architecture](vu1/VU1_ARCHITECTURE.md), [validation](vu1/VU1_VALIDATION.md), [SIMD research](vu1/VU1_SIMD_RESEARCH.md) |

## A longer example: movie video

Movie data reached the game but nothing appeared. The visible symptom had several causes, found one after another:

1. The runtime's own memory overlapped the game's heap.
2. The scheduler ran each batch of callbacks in reverse order, which scrambled the video stream.
3. The HLE of `sceMpegInit` discarded state that the game expected to keep.
4. Nothing told the game that its input buffer had been consumed, so decoding stopped after about 520 KiB.
5. The HLE that prepares double buffering wrote wrong addresses for display and drawing, so half of the picture was
   erased after being uploaded.

An early theory, that display circuit 1 explained the difference, was refuted by measuring the original in PCSX2.
The step-by-step notes (P3.6 to P4.2.4 and Q6 to Q10.1) are listed in the
[research index](../analysis/notes/RESEARCH_INDEX.md).

## Ideas that were refuted or dropped

Check these before proposing them again.

| Idea | Outcome |
|---|---|
| BLOCKER_002 came from wrong function boundaries | Refuted: the same failure appeared with correct boundaries |
| Display circuit 1 explained the broken movie picture | Refuted by measurements in PCSX2 |
| The orange wedges came from a wrong matrix, VIF/DMA or VU1 | Refuted: the bad positions were written by translated EE code |
| Compiling more VU1 entries is always faster | Refuted: without a compiler option for very large functions it was slower |
| An additional exact shortcut for zero results in the VU1 flags | Correct, but slower ([PERF_012C](../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md)) |

## Adding a note

Copy [`BLOCKER_TEMPLATE.md`](../analysis/notes/BLOCKER_TEMPLATE.md) for a defect, state the commit and the evidence, add a
row to the index, and follow [DEVELOPMENT.md](DEVELOPMENT.md). Include the numbers that support the conclusion in the
note itself.
