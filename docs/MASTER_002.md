# MASTER_002: XM2, the PAL-speed gameplay milestone

*27 December 2026. Target: `SLES_503.58`, PAL, 50 fields per second.*

> **Experimental gameplay milestone — PAL-speed gameplay demonstrated in tested areas.**
> XM2 is a local experimental build. It is **not** `master`, and it does not show that the game can be completed.

[Watch the recording](https://github.com/Gui-Tora/dmc-recomp/releases/tag/xm2-showcase-2026-12-27) of the manual session described below.

## What was reached

- Opening menu, NEW GAME, opening scenes, office cutscene, castle exterior and the first interior rooms of Mission 1, in one
  session started from the executable.
- An average of 50.0 fields/s in the tested areas, with a controller, on one laptop.
- In the previous local build that was measured there, the same interior dropped to about 1.5 fields/s, because its VU1 programs were not compiled.

**Fields per second are not unique images per second.** They count emulated video fields, and 50 is real time for PAL. How many
different images the game draws per second was not measured.

## Measurements

### Manual session

Played by the maintainer on 27 December 2026, from the executable, with the controller and the 50 fields/s limit on.

| Metric | Value |
|---|---:|
| Log intervals (179 of about 2 s, 7 longer) | 186 |
| Median / 5th percentile | 50.0 / 50.0 fields/s |
| Slowest 2 s interval | 50.0 fields/s |
| Slowest interval of any length | 45.3 fields/s, averaged over 34 s that include the end of a movie |
| VU1 calls in the last summary | 22,381,158, all compiled |
| Exit code | 0 |

The log only writes an interval when VU1 is used, so movies and loading are merged into long intervals (up to 64 s). **Pauses inside
movies and loading are not measured.**

### Automated session

One run of 1,195 s with recorded controller input, **started from a checkpoint in the castle**, not from the executable. The last three
minutes are a menu.

| Metric | Value |
|---|---:|
| Average | 50.0 fields/s |
| Time between fields, p50 / p95 / p99 | 20.0 / 21.2 / 21.7 ms |
| One-second windows below 49 fields/s | 2 of 1,190 (worst 48.0) |
| Longest pauses | 111, 62 and 51 ms |

The 62 ms pause appears at the same field in all four runs of this route. Its cause is unknown.

### Without the speed limit

One run from the same checkpoint. These values show the margin; they are **not** a sustained speed and not how the game is meant to run.

| Area | Average fields/s | Worst 50-field window |
|---|---:|---:|
| Castle exterior | 81.4 | 71.8 |
| Mission 1 interior, first segment | 107.0 | 63.3 |
| Mission 1 interior, second segment | 68.5 | 51.4 |
| Mission 1 interior, third segment | 63.2 | 54.4 |

The margin in the heaviest room is small.

**Conditions.** Windows 11 laptop with a Ryzen 7 7735HS and a discrete GPU, on AC power; Release build with MSVC; Vulkan GS; 50 Hz
forced; host lag limited to 50 ms; shader cache already warm. With an empty cache, an earlier variant ran at 37 to 51 fields/s while
shaders were compiled.

## What changed

| Change | Measured effect | Where the source is |
|---|---|---|
| Vulkan GS based on paraLLEl-GS, with patch 43 | Drawing leaves the CPU | [`experiment/xm2`](https://github.com/Gui-Tora/dmc-recomp/tree/experiment/xm2) |
| VU1 generator that emits one fast and one exact version of each basic block, with stalls resolved while generating | VU1 in the office: from 26.2 to 2.0–2.2 ms per field | `experiment/xm2` |
| All VU1 programs of the executable compiled (10 common programs and 10 modules) | Mission 1 interior: from about 1.5 fields/s to full speed | `experiment/xm2`, patch 49 |
| DMA chains and `UNPACK` without intermediate work | 7.4 to 11.6 ms less per field in five heavy scenes | `experiment/xm2`, patches 50 and 51 |
| 12 Granite frame contexts instead of 4 | About 6 % more without the limit at the castle entrance and 13 % in the exterior | `experiment/xm2` |
| SSE2 copy of VU1 memory | Removes occasional slow starts (cause inferred, not proven) | `experiment/xm2`, patch 48 |
| Window refresh rate as an option | Steadier picture; emulated time does not change | `experiment/xm2`, patch 52 |

The VU1 interpreter and the software GS remain the reference paths.

## How it was checked

- **VU1 against our interpreter.** In the game, 767,868 calls were compared (about 201,000 in Mission 1), with no differences.
  Outside the game, an adversarial review of the first 20 entries compared 136,219 calls with no differences. Programs used by later areas have only been
  tested outside the game, with random data.
- **Packets and pictures.** In the automated route, 51,349 fields and 51,344 pictures were compared with two variants of the same build.
  One ran the VU1 interpreter in one field of every 60: one field differed in an internal cycle counter, because the interpreter's value
  had wrapped below zero. The other kept the fast VU1 code but not the DMA, `UNPACK` and Granite changes. The Mission 1 interior has **not**
  been compared with a build that runs all its VU1 code in the interpreter.
- **DMA and `UNPACK`.** 520,000 random cases, 290,304 systematic ones, 103 edge cases and 13 real lists, all equal to the original code.

These checks compare XM2 with our own reference code. **They do not prove equality with a real PlayStation 2.**

## Known defects and limits

- **Sound.** Movie sound and cutscene voices play. Music and sound effects are missing, so the part of the recording with player
  control is almost completely silent. The maintainer also reported sound out of sync with the picture.
- **Movement.** The maintainer reported wrong movement and collisions around stairs. The cause has not been investigated.
- **Messages.** The message expected before picking up the Yellow Orb does not appear. Picking it up works.
- **Pauses.** Shaders are compiled the first time an effect appears. Isolated pauses remain with a warm cache.
- **Unhandled driver requests.** The manual session logged two unanswered IOP requests. No defect has been linked to them.
- **Not validated:** combat, enemies, damage, bosses, wider collision, later missions, saving in this build, and the ending.
- **One machine** was used. Vulkan validation layers have not been run.
- GPU builds cannot save development checkpoints.

## Reproducibility

- **Source.** `experiment/xm2` reproduces the PS2Recomp sources compiled for XM2, file by file, except for two comments. This was checked with
  `pipeline.py` from a new clone.
- **Partial build.** On 28 December 2026 the changed runtime sources and the VU1 programs were compiled from that branch and linked with the
  remaining objects of XM2. From a castle checkpoint, 98,785 VU1 calls equalled the interpreter's and a one-minute run stayed at
  50.0 fields/s.
- **Not demonstrated.** A complete build from a clean clone has not been made. The XM2 executable was linked from objects of earlier
  incremental builds.
- **Not distributed.** The executable contains code translated from the game, so it is not published. Logs, checkpoints and
  generated code are not published either.

## Next

Combat and later areas, sound effects and music, stairs and interaction messages, shader compilation, and a build from a clean clone. An updated
PS2Recomp base was tested separately; it still stops at an early scene because of a split VIF1 texture transfer, so XM2 does not use it.
