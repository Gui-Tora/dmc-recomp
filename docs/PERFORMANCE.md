# Performance

PAL runs at 50 fields per second. Movies reach that speed. Before patch 47, 3D scenes ran at roughly a tenth to a
fifth of it.

> **All tables here predate patch 47**, which is now in `master`. It restores effects such as fire and smoke, and so
> changes the work in each scene. Do not compare these figures with builds that include it. They are not
> measurements of the current `master` either: each table states its commit or build.
>
> A new baseline has not been measured. Diagnostic runs show that some scenes are slower with the patch: see
> [below](#slowdown-observed-with-patch-47).

**XM2.** An experimental build, not `master`, averaged 50 fields/s in the tested areas of the opening and Mission 1, with patch 47
included. Its measurements are in [MASTER_002.md](MASTER_002.md#measurements) and must not be mixed with the tables below.

## Slowdown observed with patch 47

*Diagnostic runs of 26 December 2026 with the software GS, not a benchmark. Fields per second.*

| Scene (fields) | GS | Runs per build | Without 47 | With 47 |
|---|---|---|---|---|
| First castle area, player control (28000–28300) | Synchronous | 2 | 7.0 | 4.1–4.2 |
| Castle entrance cutscene (26800–27600) | Synchronous | 2 | 6.6 | 3.0 |
| Castle gate opening (26780–26960) | Synchronous | 2 | 7.6–7.7 | 1.5 (lowest 1.2) |
| Whole office cutscene (17000–23000) | Asynchronous | 1 | 7.7 | 6.4 |
| Office fire (21800–22400) | Asynchronous | 1 | 8.8 | 4.3 |

- **FACT, slowdown:** these scenes run slower with the patch and the software GS.
- **FACT, rasteriser:** in the office runs the drawing thread spent about 20 % more time on almost the same number of GS
  commands (+0.1 %). In the castle, VU1 time per field did not change; the time of the rasteriser was not measured
  separately there.
- **INFERENCE, cause:** the extra time goes into drawing the fire, smoke, dust and mist that were missing or wrong before.
  No test has isolated it.
- **Not measured:** the effect on speed with the experimental Vulkan GS.

**Conditions:** incremental Release builds (MSVC, Ninja) that reused existing objects of the generated code; diagnostic
executables; compiled VU1 enabled, generated with `--fast-flags` (off by default) and 17 entries; 50 Hz forced; start from
development checkpoints. A GS recorder was installed in the castle runs of both builds. System load was not controlled. Do
not compare these figures with the tables below.

## Latest baseline, before patch 47

*Commit `a635f7b` (42 patches), Release, 4 December 2026. Fields per second, higher is better. Two runs each unless one
value is shown.*

| Scene | Synchronous GS (default) | Asynchronous GS |
|---|---|---|
| Main menu into movie | 50.00 / 50.00 (PAL limit) | 50.00 / 50.00 (PAL limit) |
| Office cutscene | 6.55 / 6.71 | 10.84 / 10.97 |
| Castle, entrance cutscene | 5.10 / 5.29 | 8.90 / 7.99 |
| Castle, start of player control | 4.69 / 5.01 | 8.17 / 7.26 |
| Office, shortly after NEW GAME (cold boot) | 6.03 | 9.10 |

Conditions:

- One 8-core laptop with a discrete GPU, Windows 11.
- **Compiled VU1 programs enabled** (`PS2X_VU1_NATIVE=native`, 15 entry points at that commit). They are optional;
  interpreted VU1, the default, is slower.
- 50 Hz forced, except in the cold-boot row, which used the automatic PAL profile. Host lag limited to 50 ms and movie
  sound enabled.
- All scenes except the last start from development checkpoints, which are not distributed.
- Speed is counted over fixed ranges of emulated fields: office 16450–16990, castle entrance 26800–27600, castle control
  27600–28090, office after NEW GAME 5550–6150.
- Other programs used between 1.0 and 2.4 CPU cores during the repeated runs, and repetitions differ by up to about
  12 %. The load was not recorded for the cold-boot row.
- **Availability:** the code is in `master`. Checkpoints are not published, so repeating the table needs your own.

The full report and its logs are not published. This page contains the results needed to read the figures.

`master` has changed since: two more VU1 entries were compiled (see [below](#earlier-results)), and `--fast-flags` was
added as an option that is off by default. Patches 44 to 47 came later. The complete table has not
been repeated with any of these changes.

## Where the time goes

*Same runs. Milliseconds of the game thread per field; 20 ms would be real time.*

| Scene | GS mode | Total | VU1 | Sending VU1 output to the GS | Rest |
|---|---|---|---|---|---|
| Office | Synchronous | 155 | 52 | 48 | 54 |
| Office | Asynchronous | 94 | 56 | 24 | 14 |
| Castle, entrance | Synchronous | 192 | 87 | 46 | 58 |
| Castle, entrance | Asynchronous | 118 | 83 | 18 | 18 |
| Castle, control | Synchronous | 206 | 88 | 60 | 59 |
| Castle, control | Asynchronous | 130 | 88 | 24 | 19 |

In synchronous mode, "sending" includes drawing the triangles, and "rest" is mostly drawing full-screen sprites. In
asynchronous mode, "sending" includes waiting for space in the queue.

- **The limit is the CPU.** GS rasterisation takes about 88–124 ms per field and VU1 about 52–93 ms. The recompiled EE
  code takes 2–3 ms. GPU use is about 1 %.
- **With the synchronous GS** one thread does all the work and is saturated.
- **With the asynchronous GS** the drawing thread is almost saturated and the game thread sometimes waits for it, so
  making VU1 faster does not always raise the frame rate.
- **The GS does avoidable work.** About 73 % of the sprite pixels are flat fills that go through the general path, only
  27 % of the pixels tested for triangles are inside them, and 27–38 % of covered pixels are textured before the depth
  test rejects them.

VU1 has its own page: [vu1/VU1_PERFORMANCE.md](vu1/VU1_PERFORMANCE.md).

## Earlier results

Fields (VSyncs) per second, in Release builds on the same laptop with the synchronous GS as the base. Each row is a separate
experiment with its own build and measurement window. **Compare within a row, never between rows.**

| Change | Date (2026) | Runs, before / after | Scene | Before | After | Source |
|---|---|---|---|---|---|---|
| Compiled VU1 programs, first version | 16 October | Not recorded | Office | 3.29 | 12.48 | [GAMEPLAY_001K](../analysis/notes/GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md) |
| 11 more VU1 entries, with a compiler option for very large functions | 20 October | 1 / 1 | Office | 5.49 | 6.42 | [PERF_001](../analysis/notes/PERF_001_BASELINE.md) |
| Bilinear shortcut (patch 28) | 20 October | 1 / 1 | Office | 6.42 | 6.76 | [PERF_001](../analysis/notes/PERF_001_BASELINE.md) |
| Sign test without a library call (patch 31) | 29 October | 2 / 2 | Castle | 4.70 | 5.06 | [PERF_002](../analysis/notes/PERF_002_CASTLE_BASELINE.md) |
| Asynchronous GS (candidate of patch 36) | 17–18 November | 1 / 2 | Office | 6.61 | 10.86 | [PERF_004E](../analysis/notes/PERF_004E_ASYNC_GS_HARDENING.md) |
| Same, with another program loading the CPU | 17–18 November | 1 / 3 | Castle | 4.02 | 7.13 | [PERF_004E](../analysis/notes/PERF_004E_ASYNC_GS_HARDENING.md) |
| VU1 entries `0x20e0` and `0x2c10` | 4–7 December | 3 / 3 | Office | 5.84 | 6.62 | Not published |
| Same | 4–7 December | 2 / 2 | Castle, two windows | 4.76 / 4.64 | 5.47 / 5.10 | Not published |

The 12.48 of the first row is **not** a speed that was later lost. The runtime was then dropping most of each frame's
drawing data; fixing that (patch 22) made the scene complete and slower.

For patch 31 the note gives the gain as +5 to +8 %, because the first run was slower in every component. Rows with one run
per build do not show how much runs vary.

The office row for the last change excludes two runs disturbed by other programs. With them, the gain is 7 % instead of
13 %. The same change gave no measurable gain with the asynchronous GS.

## Experimental work, not in `master`

These results come from builds with a Vulkan GS and also predate patch 47. They are not speeds of `master`. The later XM2 results
are in [MASTER_002.md](MASTER_002.md).

- **GPU GS backend.** With a paraLLEl-GS prototype, `--fast-flags` reduced VU1 time from 47.9 to 37.7 ms per field in
  the office and from 61.0 to 49.4 ms in the castle, and raised speed from 13.9 to 16.1 and from 12.0 to 13.9 fields/s
  ([PERF_012C](../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md)). The option is in `master`; these results, obtained with
  the GPU backend, do not apply to its software GS.
- **Later revision of that backend (R5).** Source on `experiment/xm2`; logs not published. With `--fast-flags`: 20.17 fields/s in the office and 14.69 in the
  castle, on 14 December 2026. Method and limits:
  [vu1/VU1_PERFORMANCE.md](vu1/VU1_PERFORMANCE.md#fast-flags-on-r5).
- **SIMD VU1 code.** Generator option `--simd`, off by default; measured with the Vulkan GS, logs not published. On top of the previous build: 30.62 fields/s in the office and 21.71 in the castle.
  Method and limits: [vu1/VU1_SIMD_RESEARCH.md](vu1/VU1_SIMD_RESEARCH.md#in-game-result).

## Adding a measurement

State the commit, patch count, build type, scene, starting point, settings, machine and unit. Alternate the variants and
repeat them, and list discarded runs with the reason. A change that alters what is drawn needs a new baseline.
