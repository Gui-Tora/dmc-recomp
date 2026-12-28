# Changelog

All notable milestones of this static-recompilation bring-up of
*Devil May Cry* (PS2, PAL `SLES_503.58`) are recorded here.

Releases are **source-only**. They never include the game, its ELF/ISO,
recompiled game code, binaries built from it, checkpoints, memory dumps or
any other material derived from the game. You need your own legally obtained
copy of the game to build and run anything.

## Experimental milestone: MASTER_002 / XM2 (27 December 2026) — not in `master`

PAL-speed gameplay demonstrated in tested areas with an experimental build. Results, checks, defects and limits are in
[docs/MASTER_002.md](docs/MASTER_002.md).

- Manual session from the executable to the first interior rooms of Mission 1: median 50.0 fields/s; lowest logged
  average 45.3, over 34 s that include the end of a movie.
- The source is on `experiment/xm2`: Vulkan GS, patch 43 and patches 48 to 52, and a block-based VU1 generator. It has not been built from a clean
  clone.
- Still open: music and sound effects, movement around stairs, interaction messages, shader pauses, combat and later missions.

## [Unreleased] — corrections after `fed3860` — still NOT PLAYABLE

Patches 44 to 47 bring the lock from 42 to 46 entries. Patch identifiers are historical: there is no patch 43 in
`master`, because that number belongs to the experimental GPU backend.

**Patch 47 changes the recompiler: rebuild the tools and generate the code again.**

### Menus and lighting

- **44** Disc module: plain copies with modes 0 and 5 are accepted, the item-read request (function 7) is handled, and the
  reported size is always that of the current read. The status menus can load their resources.
- **45** `sceGsExecLoadImage` and `sceGsExecStoreImage` use the block address they receive instead of multiplying it by 8.
  This affects menu names, icons and item pictures, the CAPCOM logo and the memory card loading screen. Minimal
  backport of part of upstream `ccc1655f`.
- **46** `sceVu0ScaleVector` takes its scale only from `f12`. Lights outside their radius no longer add light to characters
  and objects. Minimal backport of part of upstream `ccc1655f`.

### Random numbers and effects

- **47** The VU0 random register R works as measured on a console: `VRNEXT` writes its result, and there is one R per VU0
  instead of one per thread. Every random value of the game depends on it. Fire, smoke, sparks and dust were missing
  or wrong because of this defect. Five generated functions change.
- Checkpoints keep their format. Older files may not hold a real random state, and a warning is printed when that may be
  the case.
- Performance figures from before this patch are not comparable with later builds in scenes with effects. In diagnostic
  runs with the synchronous software GS, the first castle area was about 40 % slower and the castle gate scene about 80 %
  slower. The cause has not been isolated ([details](docs/PERFORMANCE.md#slowdown-observed-with-patch-47)).

### VU1

- `make_vu1c.py --simd` (PR #31): optional packed code for FMAC operations, off by default. Without it, the generated file is the same as before.

What has been checked for each patch is recorded in
[docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md#recent-corrections). Existing checkouts must move the PS2Recomp tree back to
the pinned commit before running `bootstrap`; see
[docs/BUILDING.md](docs/BUILDING.md#older-clones).

## [Unreleased] — changes in `master` since VISUAL_001 — still NOT PLAYABLE

Patch numbers refer to the order in `upstream.lock.json`; each one is documented in
[`patches/README.md`](patches/README.md). At `fed3860` there are 42.

### VU1 (PR #23, 2026-12-07, and PR #25, 2026-12-13)

- Two more VU1 entry points (`0x20e0`, `0x2c10`) are compiled: 17 in total. In the paired test, speed with the
  synchronous GS rose by 13 % in the office and by 10–15 % in the castle. No gain was measured with the asynchronous GS.
- New generator option `make_vu1c.py --fast-flags`, **off by default**: a faster exact path for the FMAC flags. Without
  it the generated file is unchanged.

### Timing (experimental, opt-in; PR #20 and #21, 2026-12-04)

- **41** `PS2X_SCHED_MAX_HOST_LAG_MS` bounds how much host time the VBlank chain tries to recover, which removes speed
  bursts after slow scenes.
- **42** `PS2X_SCHED_VIDEO_PROFILE=auto` runs VBlanks at 50 Hz when the game declares PAL; `PS2X_SCHED_VBLANK_HZ` forces
  a rate. Checkpoints now store the declared video mode (section SCHED v2). Older files still load, with an unknown
  mode; older executables reject the new files.
- Without these settings the previous 60 Hz behaviour is kept.

### Audio (PR #16, #17, #18 and #19, 2026-11-20 to 2026-11-26)

- **37** Audio mixer clocked by guest time, active by default, with optional deterministic WAV output.
- **38** Volume, master volume and fades of the streamed cutscene voice, reconstructed from the game's sound driver.
- **39** The voice resumes correctly after loading a checkpoint.
- **40** Movie sound through SPU2 ADMA. **Experimental and opt-in:** needs both `PS2X_IOP_HEAP_ALIAS` and
  `PS2X_SD_ADMA=1`.
- Music and sound effects are still silent.

### Asynchronous GS (experimental, opt-in; PR #15, 2026-11-18)

- **36** `DMC_GS_ASYNC=1` runs the software GS on its own thread, with a bounded queue and a limit on pending upload
  memory. Measured gain: ×1.64 in the office and ×1.77 in the castle, each in its own conditions.

### Graphics and translation fixes (PR #12, 2026-11-06, and PR #13, 2026-11-10)

- **32** The software GS honours `TEST.ZTE`: with it off, the depth test passes and depth is not written.
- **33** Video-memory access uses function pointers instead of `std::function`. Same results.
- **34** `PROT3W` and `LWU` follow the R5900. This removed large orange triangles from Dante's face.
- **35** Triangles that share an edge no longer draw its pixels twice, which removed bright dots in the sky.
- New bench `tools/gs_replay` to validate the software GS without running the game.

### Gameplay and VU (PR #10 and #11, 2026-10-29)

- **First playable frame, with a limited definition:** in the first castle area Dante is visible and can walk, run,
  jump and land. It does not mean that the game is playable.
- **29** Checkpoints can be saved during gameplay when the machine is at a safe point.
- **30** VU0 macro instructions update the MAC flags. Dante no longer falls through the floor after a jump.
- **31** The sign test in the compiled VU1 flags avoids a library call (+5.2 % in the castle).

### Performance (PR #7 and #8, 2026-10-20 and 2026-10-21)

- 11 more compiled VU1 entries, together with a compiler option for very large functions: 5.49 → 6.42 VSync/s in the
  office.
- **28** The bilinear filter skips three texture reads when both fractions are zero: 6.42 → 6.76 VSync/s.

### Documentation

- PR #14 (2026-11-18): notes for VISUAL_007–009 and PERF_004A–E.
- PR #22 (2026-12-04): README status and the
  [development footage release](https://github.com/Gui-Tora/dmc-recomp/releases/tag/footage-2026-12-04), which contains
  recordings, not a build.

### Notes on the older entries below

They are kept as written. Since then:

- VISUAL_001 is no longer under review: it was merged in PR #6 on 2026-10-19.
- "No first playable frame" (GAMEPLAY_001L) and "no gameplay frame with player control" (`v0.1.0-alpha`) stopped being
  true with PR #10.
- The 12.48 VSync/s of GAMEPLAY_001K cannot be compared with later figures. The runtime was then dropping most of each
  frame's drawing data, which patch 22 corrected.
- Movie audio, silent in `v0.1.0-alpha`, is available as an option since patch 40.

## [Unreleased] — VISUAL_001 (under review) — still NOT PLAYABLE

### Fixed (general PS2Recomp runtime patches 26–27)

- **26** libgraph HLE: `sceGsSetDefDispEnv`, `sceGsSetDefDBuffDc` and `sceGsSetDefDBuff` derive `PMODE`,
  `SMODE2` and `DISPLAY` from the video mode set by `sceGsResetGraph` (MAGH/DW from the width, NTSC/PAL
  DX/DY bases, `DH = 2h−1` in field mode), as the SDK does. They were fixed values for any mode.
- **27** Host presentation composes both PCRTC circuits: each circuit uses its own `DISPLAY` geometry, field
  mode reads `(DH+1)/2` rows (each covering two raster lines), and circuits are placed at `DX/DY` with the
  usual `PMODE` blending.
- Together they remove the displaced strip and the green band of the letterboxed office scene, and the
  picture goes from a flattened 512×224 to 512×448. A cold boot produces the same display registers as
  PCSX2.

### Known limitations

- Checkpoints saved before patches 26–27 carry the old display setup (and the HLE `g_gparam` is not part of
  a checkpoint), so they look worse with the new presentation; the checkpoint compatibility identity does
  not reject them yet.
- The picture is shown at its buffer aspect (pillarboxed), not stretched to 4:3; fields are not woven.

## [Unreleased] — GAMEPLAY_001L (merged in PR #5, not released)

### Fixed (general PS2Recomp runtime/recompiler patches 20–25)

- **20** IPU `IDEC` decoding plus `toIPU`/`fromIPU`/`fromSPR` DMA and `sceDmaRecvI`: the IPU movie-texture
  path no longer aborts after movie `0x231`.
- **21** SIF RPC: HLE IOP RPC servers use host-side handles instead of a pool in EE RAM that overwrote game
  data (resource `0x6A`).
- **22** VIF1/GIF/VIF0 source-chain DMA: whole chains are walked (DMC's office chains are 9–17 k tags; the
  old 4096-tag limit silently dropped most of each frame), with exact cycle detection, a 2^18-tag safety
  budget and explicit errors.
- **23** Recompiler: VU0 macro `VCLIPw`, `VDIV` and `VFTOIn` follow the PCSX2 interpreter (clip bit order
  and `|w|`, x/0 → ±max, float→int saturation).
- **24** VIF1 `UNPACK V4-5` expands RGBA5551 like the hardware (`<<3`, alpha to bit 7). DMC stores its
  skinning weights there; 8× smaller weights collapsed skinned vertices towards the world origin.
- **25** Builds with `PS2X_ENABLE_FFMPEG=OFF` compile again: the MPEG decoder stub gets `drained()`
  (always true). Patch 10 had added the method only to the FFmpeg decoder. With FFmpeg on, the compiled
  code is unchanged.

### Changed (DMC-specific)

- `_capVu0ecossin` and `Get_light_str` run their native bodies (15 `ret0` stand-ins remain).
- Game override with libipu's `sceIpuInit` table layout for this ELF.

### Observed (office cutscene)

- Characters and geometry are drawn: Trish on the motorbike, the trophy wall, lit doors. The large black
  foreground wedge is gone.
- Still open:
  - a horizontal band in the letterboxed presentation;
  - dark foreground figures not yet compared with the original;
  - six `InterpNode 0/0` corner cases of the experimental near-clip path;
  - 15 `ret0` stand-ins.
- Performance: about 3–5 VSync/s in the office (5.1 measured on a clean Release build with compiled VU1).
  The whole frame now reaches VU1/GS.
- No first playable frame.

## [Unreleased] — GAMEPLAY_001K (merged in PR #4, not released)

### Added

- Optional VU1 programs compiled ahead of time, generated locally from the
  user's own ELF (`tools/vu1_replay/make_vu1c.py`; nothing derived from the
  game is distributed). Runtime patch
  `GAMEPLAY_001K_vu1_native_dispatch.patch`: `PS2X_VU1_NATIVE` =
  `interpreter` / `native` (with full rollback and interpreter fallback) /
  `verify` (call-by-call comparison). Unset keeps the original behaviour.
- `tools/vu1_replay/`: generator, offline VU1 bench, differential fuzzing and
  dispatcher integration tests.

### Measured

- Post-intro office scene, Release, same emulated window: 3.29 → 12.48
  VSync/s with compiled programs; VU1 host time per VSync 280.9 → 25.6 ms.
  Verify mode: hundreds of thousands of calls compared in game, zero
  differences. Still **NOT PLAYABLE**; the `sceDmaRecvI` blocker is unchanged.

## [v0.1.0-alpha] — 2026-10-15 — NOT PLAYABLE

First public pre-release. It packages the research and runtime work done so
far; it is a development snapshot, **not** a playable build.

Target ELF: `SLES_503.58`, SHA-256
`d0753a6b3b2f00802a50758a872d8cf051725aa31c839aa8894eee30ce58bab4`,
CRC32 `77654AD2`, entry `0x00100008`. Recompiler: `ran-j/PS2Recomp` baseline
`14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7` + 18 documented patches
(`patched_commit` `585c347e4cf3e26c804b561b3f2d5aa27b0fe1ae`).

### What works (observed on the target ELF)

- Cold boot from the original ELF through the symtab-derived function
  baseline (BLOCKER_001).
- CD resource reads and movie/PSS streaming through HLE services for the
  game's `CDMODULE.IRX` RPCs (BLOCKER_002, BLOCKER_003, GAMEPLAY_001D–001G).
- PSS movie playback with legible picture: MPEG decode via FFmpeg, guest
  `viBuf` re-decode, `sceGsSetDefDBuffDc` display/draw environment fixes
  and field presentation (BLOCKER_004).
- Memory-card screen, language selection, content-warning screens, title
  and main menu.
- NEW GAME: the intro movie (`0x232`) plays to completion.
- The real-time office cutscene after the intro is rendered in 3D (VU0
  `vf0` hard-wired to `(0,0,0,1)`, VIF1 `CHCR.TTE` tag transfer), with
  visual defects. Its event script no longer stalls; in one ~46-minute
  Release run it reached its end, followed by movie `0x231` and the loading
  of the next scene, where the game stops (see Incomplete).
- First audible game audio: the cutscene's streamed XAG voice track, played
  through a high-level emulation of the game's `TSNDDRVM.IRX` sound driver
  reconstructed from the IRX itself.
- Development checkpoints (`.dmck`, format v2, runtime ABI 2) with a
  compatibility identity independent of the executable build; F9 or a
  trigger file saves them to a configurable path without ever overwriting.

### Added in this release cycle (GAMEPLAY_001J)

- `GAMEPLAY_001J_vu0_vf0_hardwired.patch`: VU0 `vf0` reads as `(0,0,0,1)` in
  every guest thread (previously zero, which blacked out the 3D scene).
- `GAMEPLAY_001J_tsnddrvm_xag_service.patch`: `TSNDDRVM` SIF RPC service
  (SID 0 packed command queue, SID 1 `XagChkStandby`/`XagChkPlay`), XAG
  channel state machine, CD streaming of the voice file, SPU-ADPCM decode
  and host audio output; enabled only by the `devil-may-cry-pal` IOP
  profile; state serialized in checkpoints; `DMC_TSND_AUDIO=0` mutes it.
- `GAMEPLAY_001J_checkpoint_save_path_and_trigger.patch`:
  `PS2X_CHECKPOINT_SAVE_PATH` and `PS2X_CHECKPOINT_TRIGGER_FILE`.
- Research note
  [`GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md`](analysis/notes/GAMEPLAY_001J_VISUAL_TRANSITION_DIAGNOSIS.md),
  including a CPU profile and the retracted hypotheses.

### Incomplete

- **Not playable:** no gameplay frame with player control has been reached.
- After the intro the game stops at the unimplemented stub `sceDmaRecvI`
  (`Movie_texture`, IPU hardware movie textures used by the next scene).
- Performance: about 3–4 VSync/s in 3D scenes on a Release build (PAL needs
  50); ~83% of the game thread is spent in the VU1 interpreter.
- Audio: only the XAG voice/stream channels. Sound effects, background
  music and movie audio are silent. XAG audio plays at real-time speed and is
  **not synchronized** with the slower emulated picture.
- Visual defects in the office scene (darkness, green tint, holes, display
  circuit 1 position).
- 17 game functions are still replaced by documented diagnostic `ret0`
  overrides; several VU0 translator semantics (CLIP/MAC/DIV/SQRT/FTOI) are
  known to be incomplete.
- A checkpoint after the intro cannot be saved yet (`CDMODULE: movie stream
  active` safe-point condition).

### Not validated

- Only the PAL `SLES_503.58` ELF above has been tested. Other regions and
  revisions are unsupported.
- Only Windows 11 x64 with Visual Studio 2022 has been used to build.
- The TSNDDRVM HLE models only what this game's cutscene path was observed to
  use; the remaining driver functions have not been exercised.
- No comparison of audio timing against original hardware or PCSX2.

### Tests

- `ps2x_tests`: 268 passing; the remaining failures are the same
  pre-existing set as the baseline before GAMEPLAY_001J.
- Checkpoint self-tests (`DMC_CHECKPOINT_SELFTEST=1`): 97 PASS / 0 FAIL.
- The patch set replays deterministically onto the baseline and reproduces
  the recorded `patched_commit`.

[v0.1.0-alpha]: https://github.com/Gui-Tora/dmc-recomp/releases/tag/v0.1.0-alpha
