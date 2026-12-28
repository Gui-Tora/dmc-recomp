# VU1 validation

How the compiled VU1 programs are shown to behave like the interpreter, and what that does not show.

| Version | Validation described here | Published |
|---|---|---|
| `master` (`fed3860`) | Offline bench, dispatcher tests, `verify` mode, all October results, `--fast-flags` | Yes |
| R5 + `--fast-flags` (GPU GS) | In-game verify, GIF and image comparison | No; data included below |
| SIMD option | See [VU1_SIMD_RESEARCH.md](VU1_SIMD_RESEARCH.md) | Generator yes |

## Principle

The interpreter is the oracle. A compiled call is accepted only if **everything observable** is identical, bit for bit:

- `vf0`–`vf31`, `vi0`–`vi15`, ACC, Q, P, I and R;
- MAC, status and clip flags;
- PC, halt and branch state, D and T state, TOP and ITOP;
- elapsed VU1 cycles;
- all 16 KiB of data memory;
- every PATH1 packet, in order.

There are no tolerances. Comparing the packets as well as the registers matters because PATH1 is what the player sees.

## Layers

*Version: `master`, published.*

1. **Replay of captured calls.** `vu1_replay` loads VU1 calls captured from the game and runs them through the
   unmodified interpreter, to check the capture itself, and through the compiled code.
2. **Differential fuzzing.** Each captured call is mutated: data bits, special floating-point values and VI registers.
   Interpreter and compiled code must agree, or the compiled code must refuse.
3. **Dispatcher tests.** Compiled chains, going back to the interpreter, rollback, verify mode and strict mode.
4. **Negative controls.** Deliberate one-bit and one-field differences must be reported. A capture with three planted
   differences must give exactly three.
5. **`verify` in the game.** Every call that has a compiled program runs both ways while the game plays. With `PS2X_VU1_VERIFY_STRICT=1` the
   process stops at the first difference.

The negative controls are essential: "0 differences" is only useful if the comparator is known to detect one.

## Results: compiled programs

*Version: `master`, published.*

| Check | Result | Source |
|---|---|---|
| Captured office calls | 3,779 of 3,779 identical | [GAMEPLAY_001K](../../analysis/notes/GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md) |
| Fuzzing | 30,232 runs: 26,620 compared and identical, the rest refused; 0 differences | GAMEPLAY_001K |
| In-game verify, office, first four entries | 274,436 and 274,873 calls, 0 differences | GAMEPLAY_001K |
| In-game verify, 11 more entries | 341,562 calls, 0 differences | [PERF_001](../../analysis/notes/PERF_001_BASELINE.md) |
| In-game verify, castle, patch 31 | 362,767 calls, 0 differences | [PERF_002](../../analysis/notes/PERF_002_CASTLE_BASELINE.md) |
| Captured castle calls | 2,772 replayed exactly; 2,715 have a compiled program and match, 57 have none | [PERF_003](../../analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md) |

A *refusal* is not a failure. The compiled program reported that it could not run the input, and the interpreter ran it
instead.

## Results: `--fast-flags`

*Version: `master`, published, off by default. Source: [PERF_012C](../../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md).*

- **Proof.** The note proves each exponent condition for round-toward-zero arithmetic.
- **Directed and random tests.** About 556 million cases against the real helper functions, 0 differences.
- **Fuzzing.** 26,620 (×8) and 106,642 (×32) compared runs, 0 differences.
- **In-game strict verify.** Office: 762,090 calls. Castle: 835,691 calls. 0 differences, 0 skipped.

The general guarantee comes from the proof. The tests check that the generated code matches its assumptions.

## Results: R5 with `--fast-flags`

*Version: local GPU GS revision (43 patches), 14 December 2026. Neither the build nor the original note is published, so
these results cannot be reproduced from this repository. Obtained before patch 47.*

Method: the same strict verify, plus two builds that differ only in the VU1 object. In both, a digest of all GIF
traffic was taken per VSync tick, and the presented frames were hashed.

| Check | Office | Castle |
|---|---|---|
| Strict verify (software GS) | 819,231 calls, 0 differences | 858,659 calls, 0 differences |
| GIF digest per tick, without and with the option | 620 of 620 identical | 960 of 960 identical |
| Presented frames | 147 of 147 identical | 140 of 140 identical |

## Reproducing

*Version: `master`, published.*

The commands are in the [tool README](../../tools/vu1_replay/README.md). Generation is deterministic. The SHA-256 of
the output starts with `10a82da7` by default and with `52a7c46b` with `--fast-flags`; both were regenerated and checked
while preparing this document.

Captures contain game data and are not distributed, so the offline results need a capture made from your own copy.

Repeat the whole set after changing the generator, `vu/ps2_vu1_native.h`, the compiler, its floating-point options, or
the PS2Recomp interpreter.

## What this does not prove

- **Not hardware accuracy.** Both routes could share the same error.
- **Not full coverage.** The in-game runs cover the office scene and the castle cinematic. Some entries were called only
  a few times: `0x27c8` and `0x2700` were called 4 times each in the PERF_002 run.
- **Not identical images across routes.** The software GS can round differently depending on the route. See
  [VU1_ARCHITECTURE.md](VU1_ARCHITECTURE.md#xgkick-path1-and-the-gif).
- **Not reproducible input timing.** In some runs the packet streams diverged in time because input was timed by the
  host. Runs with an aligned start matched in 5 of 5 cases (GAMEPLAY_001K).
