# vu1_replay — compiled VU1 programs and offline VU1 bench (GAMEPLAY_001K)

Nothing here contains game data. `make_vu1c.py` builds C++ from **your own** ELF into `recomp/vu1c/`
(ignored by Git); the bench reads local capture directories (also kept out of Git).

## Generate the compiled VU1 programs (optional)

```
python tools/vu1_replay/make_vu1c.py                 # default: --elf original/SLES_503.58 --out recomp/vu1c
python scripts/pipeline.py build                      # or the usual incremental build
```

`make_vu1c.py` checks the ELF SHA-256 against `dmc_vu1_programs.json`, rebuilds the 16 KiB VU1 micro
memory by applying the VIF1 `MPG` commands listed there (file offsets in the ELF), checks the image hash
the runtime keys on (`a0dbee2aeac4dafa`) and writes `recomp/vu1c/vu1c_<hash>.cpp`. Any mismatch stops
it without writing anything. The root `CMakeLists.txt` compiles whatever `.cpp` it finds in
`recomp/vu1c/`; with none, the build and the game are unchanged (interpreter only).

### Optional: exact fast path for the FMAC flags (`--fast-flags`, PERF_012C E1a)

```
python tools/vu1_replay/make_vu1c.py --fast-flags     # off by default
```

Each FMAC lane of the generated code normally computes its MAC/status flags with `vu1c::exactFlags`
(and, for MADD/MSUB, `vu1c::productSticky`) from a `long double` evaluation of the exact result. With
`--fast-flags` the generator first checks the biased exponent of the `float` result (and of the
intermediate product for MADD/MSUB); when that alone proves there is no zero, underflow or overflow and
the value is not saturated or flushed, the flags are just the sign and the slow path is skipped. Every
other case runs the unchanged exact path, so results, MAC/status/sticky flags, cycles and PATH1 packets
are identical. Conditions and proof: `analysis/notes/PERF_012C_VU1_FAST_FLAGS.md`.

- **Reproducibility:** without the option the output is byte-identical to the generator without it
  (`vu1c_a0dbee2aeac4dafa.cpp` SHA-256 `10a82da7…`); with it, `52a7c46b…`.
- **Build requirement:** the gain depends on the Release `/d2OptimizeHugeFunctions` option that the root
  `CMakeLists.txt` applies to `recomp/vu1c/*.cpp` (PERF_001). The bench `CMakeLists.txt` of this
  directory does not apply it: use the bench for correctness only, not to time this option.
- **Cost:** the VU1 object grows from 236 499 to 347 919 bytes of `.text` (+47 %) and compiles in
  about 63–84 s instead of 45 s.
- **Equivalence limits:** the proof assumes the current code generation (`/fp:precise`, no FMA
  contraction, no FTZ/DAZ, round-toward-zero via `vu1c::RoundingScope`, operands normalised by
  `vu1c::nrm`). After changing compiler, options or `vu/ps2_vu1_native.h`, rerun the regression
  procedure below and the in-game strict verify.
- MAC/status stay exact: the micro memory image contains `FMAND` readers (`0x0740`, `0x2500`,
  `0x3110`), so they must never be dropped.

### Optional: packed FMAC (`--simd`)

```
python tools/vu1_replay/make_vu1c.py --simd           # off by default
```

`vu1_simd.py` computes the four lanes of each FMAC, with their exact flags, using SSE4.1. Everything else is generated as
before, so results, flags, cycles and PATH1 packets are meant to be identical; the output starts with `1772e44e`. It
replaces the FMAC emission that `--fast-flags` changes. It also needs the Release `/d2OptimizeHugeFunctions` option. Method, checks and limits:
[`docs/vu1/VU1_SIMD_RESEARCH.md`](../../docs/vu1/VU1_SIMD_RESEARCH.md).

Run-time selection (runtime patch `GAMEPLAY_001K_vu1_native_dispatch.patch`):

| `PS2X_VU1_NATIVE` | Behaviour |
|---|---|
| unset | original code path (default) |
| `interpreter` | dispatcher bookkeeping, every call interpreted |
| `native` | compiled program when available, interpreter otherwise (with rollback) |
| `verify` | interpreter authoritative; compiled program run on copies and compared field by field (every `VU1State` field, data memory, PATH1 packets, cycle count) |

`PS2X_VU1_VERIFY_STRICT=1` (verify mode): report the first divergence, then stop the process with exit
code 3. Without it, verify logs divergences and continues.

Diagnostics: `PS2X_VU1_STATS_SEC=<s>` (statistics line), `PS2X_VU1_PATH1_HASH=1` (hash of every 1000
PATH1 packets), `PS2X_VU1_TRACE_CALLS=<n>` (input/output hashes of the first n calls).

## Files

| File | Role |
|---|---|
| `make_vu1c.py` + `dmc_vu1_programs.json` | Reproducible generation from the user's ELF (manifest = metadata only). |
| `gen_vu1c.py` | Generator: one C++ function per micro-memory image for the listed entries ("compiled scoreboard"); entries whose reachable code is outside the supported subset are rejected. |
| `vu1_simd.py` | FMAC emission for `--simd`. |
| `vu1isa.py` | VU1 micro-instruction decoding. |
| `vu1c_support.h` | Forwards to the runtime's `vu/ps2_vu1_native.h`. |
| `main.cpp` | Offline bench: replays captured `MSCAL`/`MSCNT` calls through the unmodified interpreter and compares bit for bit; compiled A/B, differential fuzzing, dispatcher integration tests. |
| `function_table_stub.cpp` | Empty guest function table so the bench links against `ps2_runtime.lib`. |

## Bench

Build against an existing vendor-root build tree (no runtime rebuild):

```
cmake -S tools/vu1_replay -B <build> -G "Visual Studio 17 2022" -A x64 -DPS2X_PREBUILT_DIR=<vendor build> ^
      -DVU1C_GENERATED=<repo>/recomp/vu1c/vu1c_a0dbee2aeac4dafa.cpp
cmake --build <build> --config Release
```

```
vu1_replay <cap>                          # interpreter replay vs capture
vu1_replay <cap> --profile 1              # + cycle-by-cycle profile
vu1_replay <cap> --native 1 --repeat 5    # + compiled A/B and timing
vu1_replay <cap> --native 1 --fuzz 8      # + differential fuzzing with follow-up MSCNT calls
vu1_replay <cap> --dispatch-tests 1       # dispatcher integration tests T1-T9
vu1_replay <cap> --dispatch-tests 1 --strict-exit 1   # must terminate with exit code 3 (strict verify)
```

The captures were produced by temporary GAMEPLAY_001K instrumentation (`DMC_VU1_CAPTURE_DIR`), retired
from the runtime after the phase; its diff is kept locally with the evidence. Exit code 0 only if every
comparison reports zero differences.

Regression procedure after any change to the generator, `vu/ps2_vu1_native.h`, the dispatcher or the
interpreter: `--dispatch-tests 1`, `--native 1 --fuzz 8` on the office capture (all zero) and
`--native 1` on the perturbed capture (exactly the three planted differences). For `--fast-flags`,
repeat it with the bench built from the `--fast-flags` output, and run the game with
`PS2X_VU1_NATIVE=verify PS2X_VU1_VERIFY_STRICT=1` (0 divergences, 0 skipped, 0 refused).
