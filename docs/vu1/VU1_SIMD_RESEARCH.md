# VU1 SIMD research

An experimental generator that computes the four FMAC lanes, **including their exact flags**, with SSE instructions.

> **Status: opt-in generator option** (`make_vu1c.py --simd`, off by default), in
> [`vu1_simd.py`](../../tools/vu1_replay/vu1_simd.py). Without the option the generated file does not change. With it, the
> generated file is the one that was compiled for the measurements below, except for two comment lines. This document
> contains the method and data because the original note is not published.
>
> All measurements are from 14 December 2026. They predate patch 47, so they were taken before `VRNEXT` was corrected, and
> they used a Vulkan GS. **They are not the speed of `master`.**

| Name | Meaning | Published |
|---|---|---|
| Base | Default generator output in `master` | Yes |
| E1a | `--fast-flags`, scalar | Yes, off by default |
| R5 | Local GPU GS revision used for the in-game runs | No |
| S3 / "SIMD" | The option described here (`--simd`) | Yes, off by default |

## Question

*Version: analysis of the E1a output of `master`.*

After `--fast-flags`, the VU1 object still contained no packed arithmetic. Every lane was computed alone, and the
function made 5,936 helper calls. Could one instruction handle four lanes without giving up bit-exact flags?

## Design

*Version: SIMD option.*

For each FMAC instruction:

1. normalise the operands with packed integer comparisons and blends;
2. compute the `float` result with `mulps`, `addps` or `subps`;
3. compute the exact result in binary64, two lanes at a time, with `mulpd`, `addpd` or `subpd`;
4. derive zero, sign, underflow and overflow for all lanes with comparisons and `movmskps`;
5. apply saturation and flush-to-zero with blends.

There are **no branches** and no shortcut: every lane gets its full exact flags every time. The four results are then
handed to the unchanged code that handles write masks, latencies, stalls, Q, clip and XGKICK. Only the FMAC emission
changes.

It needs SSE4.1 for the blends. AVX2 was not evaluated.

## Variants compared

*Version: isolated micro-benchmark; the benchmark itself is not published.*

- **Configuration:** the compiler options of the VU1 object in the game (`/O2 /Ob2 /d2OptimizeHugeFunctions`, precise
  floating point, no `/arch`), with the machine idle.
- **Limits:** it measures the arithmetic of two loops, not the game. Speed-ups here do not carry over to fields per second.

Two hot loops of the real microcode were timed: A with 30 FMAC instructions (105 lanes) and B with 39 (154 lanes).
Inputs were 3,779 states built from captured VU1 calls: the real register file, with a random half of the vector
registers replaced by real data from the same call's memory. Values are medians of 7 alternating rounds, with the copy cost subtracted.

| Variant | A, ns per instruction | B, ns per instruction |
|---|---|---|
| S0: E1a as generated | 38.0 | 51.9 |
| S0t: S0 with the calls removed | 24.5 (×1.55) | 37.1 (×1.40) |
| S1: packed arithmetic only | 31.4 (×1.21) | 35.9 (×1.44) |
| S2: packed arithmetic and normalisation, scalar flags | 20.6 (×1.84) | 25.9 (×2.00) |
| **S3: packed, exact flags included, no branches** | **8.7 (×4.36)** | **12.9 (×4.02)** |
| S3f: packed with the E1a shortcut and fallback | 19.0 (×2.00) | 24.9 (×2.08) |

**S3f is the useful negative result.** The E1a condition holds for about 82% of lanes, but a packed instruction needs
all its active lanes to pass. At least one lane failed in 52% (A) and 59% (B) of the instructions, so the fallback ran
most of the time. A shortcut that pays off per lane does not pay off per vector; computing everything was faster.

## Exactness

*Version: SIMD option.*

The strict verify runs used the software GS. The GIF and image comparisons used the R5 Vulkan GS. In both cases only the
office and the castle cinematic were covered: menus, movies and other rooms were not.

| Check | Result |
|---|---|
| States built from captured calls, both loops, compared after every instruction | 3,779 × 2, 0 differences |
| Boundary values: 372 values, all operation forms and masks | 138,384 runs × 250 instructions, 0 differences |
| Random values biased to limits and cancellation | 400,000 runs, 0 differences |
| Offline test set of [VU1_VALIDATION.md](VU1_VALIDATION.md) | Same normalised output as the scalar versions |
| Strict verify in game, office | 797,208 calls, 0 differences |
| Strict verify in game, castle | 833,520 calls, 0 differences |
| GIF digest per tick, against R5 + E1a | 626 of 626 and 960 of 960 identical |
| Presented frames, against R5 + E1a | 147 of 147 and 141 of 141 identical |

Without its own option, the prototype writes the same bytes as the published generator, both by default and with
`--fast-flags`.

Unlike E1a, there is no separate written proof. FACT: no difference was found in the checks above. INFERENCE: it is
exact in general, because each lane performs the same IEEE operations as the scalar helper.

## In-game result

*Version: R5 + E1a compared with R5 + E1a + SIMD. Not published.*

The method is the one described for R5 in [VU1_PERFORMANCE.md](VU1_PERFORMANCE.md#fast-flags-on-r5): the three variants
were measured in the same session, with four timed runs per variant and scene.

- **Configuration:** Release, Vulkan GS (R5, 43 patches), 50 Hz forced, host lag limited to 50 ms, movie sound on, AC power.
  The builds differ only in the VU1 object.
- **Windows:** office 16450–16990 and castle 26800–27590, from checkpoints. No run was excluded.
- **Limits:** two scenes, one machine. The gain with the software GS of `master` has not been measured.
- **Availability:** none of the three builds can be reproduced from this repository. The base generator and
  `--fast-flags` can.

| | Office E1a | Office SIMD | Castle E1a | Castle SIMD |
|---|---|---|---|---|
| Fields/s | 20.17 | **30.62 (×1.518)** | 14.69 | **21.71 (×1.478)** |
| Range of the four runs | 19.58–20.42 | 30.42–30.74 | 14.49–14.83 | 21.51–22.07 |
| VU1 ms per field | 35.50 | 18.95 (−46.6%) | 46.72 | 25.13 (−46.2%) |
| ns per VU1 cycle | 17.8 | 9.5 | 19.5 | 10.6 |

Against R5 without `--fast-flags`, the total gain is ×1.81 in the office and ×1.72 in the castle.

PAL real time is 50 fields/s, so neither scene reaches it. These two windows are not the heaviest moments of the game.

## Cost

*Version: SIMD option. One compilation of each object, Release, on the same machine.*

| VU1 object | E1a | SIMD |
|---|---|---|
| Compile time | 68 s | 119 s |
| Peak compiler memory | 4.0 GB | 6.1 GB |
| Code size | 347,919 B | 237,631 B |
| Calls in the function | 5,936 | 312 |

**It depends on `/d2OptimizeHugeFunctions`.** In the offline bench, which is built without it, the SIMD version is
slower than E1a: 1,058 against 539 ms.

## Open work

- Add it to the generator as an option that is off by default, and repeat the full validation.
- Measure again after patch 47, and in more scenes.
- Profile the SIMD build. The remaining cost is expected to be mostly stall checks (HYPOTHESIS).
- Protect the generated file against fast floating-point options. See
  [VU1_KNOWN_LIMITATIONS.md](VU1_KNOWN_LIMITATIONS.md#floating-point-options).

## For other projects

The technique does not depend on this game: compute the exact value in binary64 lanes, derive the flags with
comparisons, and avoid branches. It should suit any VU recompiler that needs exact MAC and status flags. The speed-up
depends on how much time that recompiler already spends on flags. If it computes them only when a program reads them,
most of this gain does not apply.
