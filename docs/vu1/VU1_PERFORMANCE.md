# VU1 performance

Measured cost of VU1 and the effect of each change.

> **All figures were measured before patch 47**, a later local fix to the VU0 random register that changes scene
> content such as fire, smoke and particles. No controlled VU1 benchmark exists after it. Do not compare these figures
> with builds that include it. They are not the current speed of `master`, and none was taken after `VRNEXT` was
> corrected.

<!-- AFTER PATCH 44-47: patch 47 is then in `master`: replace "a later local fix to the VU0 random register that" with "which". -->

| Version | Date (2026) | GS | Section | Published |
|---|---|---|---|---|
| `master` history | 15–29 October | Software | [Compiled programs](#compiled-programs-october) | Yes |
| Two more entries | 4–7 December | Software | [December entries](#two-more-entries-december) | Code yes; note no |
| Profile of 17 entries | 7 December | Vulkan spike | [Where the time goes](#where-the-time-goes) | Code yes; summary only |
| `--fast-flags` | 7 December | Vulkan spike | [Fast flags](#fast-flags-on-the-gpu-gs-spike) | Code and note yes |
| R5 and R5 + `--fast-flags` | 14 December | Vulkan R5 | [R5](#fast-flags-on-r5) | No |
| SIMD prototype | 14 December | Vulkan R5 | [VU1_SIMD_RESEARCH.md](VU1_SIMD_RESEARCH.md) | No |

## How to read the numbers

- **Machine:** one 8-core laptop with a discrete GPU. MSVC x64, Release.
- **Unit:** a *field* (or VSync) is one PAL display period. Real time is 50 per second.
- **Starting point:** development checkpoints, which contain game memory and are not distributed.
- **Scenes:** the *office* is the real-time cutscene after NEW GAME. The *castle* is a cinematic with more geometry.
- **Tables are separate experiments.** Builds, windows and GS back ends differ. Compare inside a table, never across
  tables.
- **"VU1 ms" depends on the route.** For interpreted calls it includes the GS work of PATH1 packets, which runs inside
  the program. For compiled calls it does not.

## Compiled programs (October)

*Version: `master` history, published. CPU software GS, synchronous.*

- **Configuration:** Release, `PS2X_VU1_NATIVE=native`, 60 Hz schedule (the 50 Hz profile did not exist yet).
- **Method:** the same range of emulated fields for each pair of builds. The number of runs is in the table.
- **Limits:** most rows have one run per build, so they do not show how much runs vary. Patch counts differ between
  rows.
- **Availability:** code and notes are public. The captures and checkpoints are not.

| Change | Date | Runs, before / after | Scene | Before | After | Source |
|---|---|---|---|---|---|---|
| Compiled code, offline bench | 15 October | 3 processes, best of 5 each | Office capture | 194.4 ns/cycle | 19.13 ns/cycle (×10.16) | [GAMEPLAY_001K](../../analysis/notes/GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md) |
| First compiled entries, in game ⚠ | 16 October | Not recorded | Office | 3.29 VSync/s | 12.48 VSync/s | GAMEPLAY_001K |
| 11 more entries, no compiler option | 20 October | 1 / 1 | Office | 5.49 VSync/s | **4.61** (slower) | [PERF_001](../../analysis/notes/PERF_001_BASELINE.md) |
| Same, with `/d2OptimizeHugeFunctions` | 20 October | 1 / 1 | Office | 5.49 VSync/s | 6.42 VSync/s | PERF_001 |
| Sign test without a library call (patch 31) | 29 October | 2 / 2, order A-B-B-A | Castle | 95.4 ms VU1 | 83.1 ms VU1 (−12.9%) | [PERF_002](../../analysis/notes/PERF_002_CASTLE_BASELINE.md) |

For patch 31, the first run was slower in every component. The note attributes a reduction of 10–12 ms per field (about
11 % after normalising) and a speed gain of about 5 % to the change.

⚠ The 12.48 VSync/s result is **not** a baseline for later rows. At that time DMA chains were cut short, so the scene
did less work. A later fix sent the complete geometry, and the same room became slower.

## Two more entries (December)

*Version: code in `master` (`c0c868d`), published. The measurement note is not published. Synchronous CPU GS.*

- **Configuration:** 42 patches, Release, compiled VU1, 50 Hz forced, host lag limited to 50 ms, movie sound on.
- **Date:** 4 to 7 December 2026.
- **Limits:** other programs used up to 3.8 CPU cores in the accepted runs. `--fast-flags` did not exist yet.
- **Availability:** anyone can build both versions; the logs are not published.

Entries `0x20e0` and `0x2c10` are short trampolines into code that was already compiled. While they were interpreted,
the calls that followed them could not run compiled either. Method: repeated runs of the builds over fixed emulated
windows; two office runs were excluded because of external load.

| Window (ticks) | Before | After |
|---|---|---|
| Office 16450–16990 | 5.84 fields/s | 6.62 fields/s (+13.4%) |
| Castle 26800–27600 | 4.76 fields/s | 5.47 fields/s (+14.8%) |
| Castle 27600–28090 | 4.64 fields/s | 5.10 fields/s (+9.8%) |

- The exclusion rule was set after seeing the data. With the two excluded runs, the office gain is +7.1%, so treat
  +13.4% as the upper value.
- Each mean comes from only two or three runs.
- With the asynchronous GS the runs were too scattered to show a gain or a loss.

## Where the time goes

*Version: 17 compiled entries, GPU GS spike branch. Published in
[PERF_012C](../../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md).*

- **Configuration and date:** Release, 50 Hz forced, without `--fast-flags`; 7 December 2026.
- **Method:** the times come from runs without a profiler, two per scene. The shares come from separate sampled runs.
- **Limits:** the shares are approximate and describe the code before `--fast-flags`. Profiling slows the game down.
- **Availability:** the code is public. The full profile is not; the note has a summary.

VU1 took 50.2 ms per field in the office and 64.3 ms in the castle, for 2.0–2.4 million VU1 cycles per field. Inside
the compiled code, by sampling:

| Work | Share |
|---|---|
| MAC, status and sticky flags | ≈51% |
| Operand normalisation | ≈13% |
| Stall checks | ≈12% |
| The FMAC arithmetic itself | ≈8% |

Most of the time went to exact flags, not to arithmetic. This led to `--fast-flags` and then to the SIMD prototype.

## Fast flags on the GPU GS spike

*Version: option in `master`, off by default; measured on the experimental GPU GS branch. Source: PERF_012C.*

- **Configuration and date:** Release, 42 patches, 50 Hz forced, host lag limited to 50 ms, movie sound on; 7 December
  2026. The two builds differ only in the VU1 object.
- **Method:** one warm-up run per build, then three rounds in rotated order.
- **Limits:** only two rounds are valid, on one machine and in two scenes.
- **Availability:** the option is in `master` and the GPU backend is on
  [`experiment/gs-vulkan-spike`](https://github.com/Gui-Tora/dmc-recomp/tree/experiment/gs-vulkan-spike).

| | Base | `--fast-flags` |
|---|---|---|
| Office, VU1 ms per field | 47.86 | 37.72 (−21%) |
| Castle, VU1 ms per field | 60.96 | 49.40 (−19%) |
| Office, fields/s | 13.91 | 16.14 (×1.16) |
| Castle, fields/s | 12.04 | 13.91 (×1.156) |
| Object code size | 236,499 B | 347,919 B (+47%) |

These are means of rounds 2 and 3. Round 1 was excluded because of external load.

The option has **not been measured with the software GS of `master`**. INFERENCE: the same milliseconds are saved, but
the relative gain is smaller, because the software GS takes a larger share of the thread.

## Fast flags on R5

*Version: local GPU GS revision (43 patches). Neither the build nor the original note is published.*

- **Configuration and date:** Release, Vulkan GS, 50 Hz forced, host lag limited to 50 ms, movie sound on; 14 December
  2026. The two builds differ only in the VU1 object.
- **Limits:** two scenes that start from checkpoints, on one machine. R5 is not `master`: its GS runs on the GPU.
- **Availability:** the option is in `master`; the R5 backend is not published, so the table cannot be reproduced.

Method, fixed before measuring: two warm-up runs, then four rounds in rotated order, giving four timed runs per variant
and scene. AC power, same windows (office 16450–16990, castle 26800–27590), no runs excluded.

| | Office R5 | Office + fast flags | Castle R5 | Castle + fast flags |
|---|---|---|---|---|
| Fields/s | 16.94 | 20.17 (×1.191) | 12.66 | 14.69 (×1.161) |
| Range of the four runs | 16.87–17.03 | 19.58–20.42 | 12.63–12.69 | 14.49–14.83 |
| VU1 ms per field | 44.99 | 35.50 (−21.1%) | 57.68 | 46.72 (−19.0%) |
| ns per VU1 cycle | 22.3 | 17.8 | 24.2 | 19.5 |

## Lessons

- **Measure in the game.** `vu1_replay` is built without `/d2OptimizeHugeFunctions` and shows no gain for
  `--fast-flags`. Use it for correctness, not for speed.
- **More compiled code can be slower** if the compiler gives up on the function.
- **Exact does not mean faster.** The rejected zero fast path (E1b) covered more than 99.9% of lanes and was exact, yet
  VU1 took 43.5 and 55.8 ms, against 37.7 and 49.4 ms for `--fast-flags`. The cause was not measured.

## Directions under study

*Not implemented and not measured in this project. None of the figures above includes them.*

HAB3X and the [OpenOutbreak](https://github.com/HAB3X/OpenOutbreak) contributors have published research that inspired the
next questions:

- **Multithreaded VIF1/VU1 execution** ([source](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/render.cpp),
  [their measurements](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/docs/PERFORMANCE.md)): could VIF1 and VU1 leave the game thread?
- **Pipeline-state specialization** ([source](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/recomp/vutranslate.py)): could the stall checks, ≈12% of the compiled code
  in the profile above, be resolved while generating it?
- **VIF1/VU1 workload recording and replay** ([source](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/vu1record.cpp)): could both be measured together, without
  the variation of a live game?

The compiled programs, `--fast-flags` and the SIMD prototype are our own earlier work. Their figures come from another game
and machine, so they are not an estimate for this one. See [ROADMAP.md](../ROADMAP.md#ideas-from-openoutbreak).

None of these figures shows that the complete game is playable at full speed.
