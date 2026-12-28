# Fast VU1 generator (experimental)

`make_vu1_fast.py` compiles the VU1 programs of *Devil May Cry* (`SLES_503.58`) to C++ like `../make_vu1c.py`, but
per basic block and without modelling the flags of every operation. It covers more programs and runs faster.
Nothing derived from the game is stored here: `dmc_vu1_fast.json` only holds hashes, entry addresses and offsets
into your own ELF. The generated files contain translated game microcode: never commit or redistribute them.

## Use

```
python tools/vu1_replay/fast/make_vu1_fast.py [--elf original/SLES_503.58] [--out recomp/vu1c]
```

It checks the SHA-256 of the ELF and the hash of every rebuilt micro-memory image, then writes 12 units:

| Units | Contents |
|---|---|
| `vu1c_a0dbee2aeac4dafa_fast.cpp` | the 20 main entries of the common image (5 programs and their `MSCNT` continuations) |
| `vu1c_a0dbee2aeac4dafa_rest_fast.cpp` | the other 5 programs of the common image (19 entries) |
| 10 more `vu1c_<hash>_fast.cpp` | one per module the game loads at `0x3980` |

- These units **replace** the output of `make_vu1c.py`; both register the same entries. The tool refuses to write if
  `--out` holds any other `vu1c_*.cpp`. `make_vu1c.py` has no such check: do not run it on the same directory later.
- `CMakeLists.txt` compiles whatever is in `recomp/vu1c/`. The tests below used MSVC 14.44, `/O2 /arch:AVX2` and
  `/d2OptimizeHugeFunctions`; the largest units take a minute or more to compile.
- Modules are only found if the runtime dispatcher identifies the common part and the module separately.
  `--print-regions` prints the table (sizes and hashes) that the dispatcher patch carries.
- `PS2X_VU1_NATIVE=native|verify` works as described in `../README.md`.
- `--dump-images <dir>` writes the micro-memory images needed by `fuzz/` (game data: keep them local).

## Why it matches the interpreter

The reference is PS2Recomp's `VU1Interpreter`: values, flags, cycles, memory and PATH1 packets.

- **Values.** Let C be zero or `2^-39 <= |x| < 2^62`. With operands in C and at most 7 products accumulated in ACC,
  no result can underflow or overflow, so FP32 rounding toward zero gives the interpreter's value. The proof is in
  `emit_fast.py`.
- **Fallback.** Every block exists twice: a fast version that tests that its results stay in C, and an exact version
  with doubles and full flags. If a test fails, the block is undone and the exact version runs.
- **Flags.** The fast path requires the sticky Z and S bits to be set on entry; otherwise the whole call runs exactly.
  MAC flags are computed only where something can observe them (the last FMAC, and those read by `FMAND`).
- **Timing.** Stalls are resolved while generating. The cost of a block must be the same on every path into each
  edge; if it is not, generation stops.
- **Refusals.** Code outside the supported patterns is rejected when generating. At run time, a call that reaches the
  cycle budget or meets an invalid GIFtag is discarded and the dispatcher runs the interpreter instead.

## What was checked

- Differential fuzzing against the interpreter (`fuzz/`): random and directed states for all 12 units, no differences.
  More than half of the random calls hit the cycle budget or an invalid GIFtag and compare nothing. Planted `FMAND`
  errors are detected in 2 of 3 units; the third one does not change any result.
- The code generated here for the 11 units other than the main one is identical, comments and symbol names aside, to
  the code used in the run below. The main unit only differs in how `FMAND` gets its MAC flags (a dedicated copy
  instead of the last value) and was fuzzed again.
- In game, one recorded play session of about 51,000 ticks (castle exterior and first mission interior) was replayed
  with one tick in 60 verified against the interpreter: 767,868 calls compared, 0 different.

## What was not checked

- Equivalence with a real PS2. The reference is the interpreter, including any inaccuracy it has.
- Enemies, bosses, videos and later missions; which modules each scene uses was not recorded.
- Compilers other than MSVC, builds without AVX2, other game versions.
- The branch-VI backup path of the generator: no program of this game uses it.

## Limits

- The entry address after some E-bit exits is not a program that can be compiled; those are listed when generating
  and stay with the interpreter.
- At most 4 `FMAND` per unit, one `XGKICK` per call (in the final block), no D/T bits.
- The generated units print one `[VU1:fast ...]` line at exit. Only `calls` and `guard` (calls sent to the exact path
  because of the sticky bits) are counted; the block counters are disabled and always 0.

## Files

`make_vu1_fast.py` (entry point), `emit_fast.py` (analysis and C++ emission), `scoreboard.py` (pipeline timing),
`dmc_vu1_fast.json` (metadata), `fuzz/` (differential fuzzer). Decoding comes from `../gen_vu1c.py`.
