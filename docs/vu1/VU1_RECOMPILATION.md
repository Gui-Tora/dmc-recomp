# VU1 recompilation

How VU1 microprograms become C++ before the game runs. The generator is specific to this project; it is not part of
PS2Recomp.

*Version: everything here is in `master` (`fed3860`) and published, except where a section says otherwise.*

## Why ahead of time

In October 2026 the VU1 interpreter took about 83% of the game thread in the first real-time 3D scene
([GAMEPLAY_001K](../../analysis/notes/GAMEPLAY_001K_VU1_PERFORMANCE_DESIGN.md)). The game uploads the same 16 KiB
microcode image in the scenes studied, so the programs can be translated once, offline.

The main design decision was to keep the interpreter's **timing model**, not only its arithmetic. VU1 code can observe
latency: a value read too early is the old one, and an XGKICK can race with later stores. Keeping the cycles also makes
it possible to compare every call field by field.

## Pipeline

```text
your ELF ──► make_vu1c.py ──► 16 KiB image ──► gen_vu1c.py ──► recomp/vu1c/*.cpp ──► game executable
             SHA-256 check    FNV-1a check     reachability     (ignored by Git)
```

1. `make_vu1c.py` checks the SHA-256 of the user's ELF against `dmc_vu1_programs.json`.
2. It rebuilds the micro memory image from 10 VIF `MPG` commands at known ELF offsets and checks its hash.
3. `gen_vu1c.py` walks the control flow from each entry and writes one C++ file.
4. The root `CMakeLists.txt` adds the file to the build if it exists. Without it the build is unchanged.

The generated file is derived from game code. It is never committed; each user generates it from their own copy.

## What is compiled

| | Pairs / entries |
|---|---|
| Non-zero instruction pairs in the image | 1,627 |
| Entries compiled | 17 (5 `MSCAL`, 12 `MSCNT`) |
| Pairs reachable from those entries | 646 |
| Entries seen in game and still interpreted | 3 (`MSCNT` at `0x21c8`, `0x2668`, `0x26b0`) |

FACT: these counts come from the manifest and from running the generator's own decoder over the image.

The entry list was built from entries **observed in the scenes studied**. Another scene may use more; those calls run
in the interpreter and appear as `noProgram`.

## Shape of the generated code

All entries of an image go into one C++ function, with one label per instruction pair and a `switch` on the entry PC.
For each pair the generator emits, in this order of concern:

- **Stalls.** The cycle advances to the latest "ready" time of the registers the pair reads.
- **Budget.** If the call would pass its cycle limit, return `Budget`.
- **Arithmetic.** The upper and lower operations, with VU operand rules: denormals become signed zero, and infinities
  and NaNs become the largest finite value.
- **Flags.** MAC, status and sticky flags of every FMAC lane.
- **Delayed results.** Q, clip flags and branch-visible VI values become visible at their exact cycle.
- **XGKICK.** The active transfer advances before stores.

Helpers live in `vu/ps2_vu1_native.h`, added by patch 19.

### Exact flags

The flags depend on the **exact** result, not on the rounded `float`. A sum can round to a normal number although the
exact value underflowed. The helper `exactFlags` therefore evaluates the operation in binary64 (`long double` in MSVC
x64) and derives zero, sign, underflow and overflow from it.

It is tempting to skip flags that no program reads. The compiled code contains no reader of MAC or status flags, but
the full image has three `FMAND` instructions (`0x0740`, `0x2500`, `0x3110`), and at least one belongs to entries that
run in the interpreter and inherit state from compiled code. The flags are kept exact.

### Optional fast path: `--fast-flags`

*Version: `master`, published, **off by default**. Internal name: E1a.*

For most lanes, the exponent of the rounded result already proves that no zero, underflow or overflow is possible. The
only flag left is the sign:

| Operation | Condition on biased exponents |
|---|---|
| ADD, SUB, MUL | 1 ≤ e(u) ≤ 253 |
| MADD, MSUB | 2 ≤ e(u) ≤ 253, 1 ≤ e(p) ≤ 253 and e(p) ≤ e(u) + 21 |
| Intermediate product | 1 ≤ e(p) ≤ 253 |

Here *u* is the rounded result and *p* the rounded product. If the condition fails, the original exact call runs. The
proof and the tests are in [PERF_012C](../../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md).

The proof assumes round-toward-zero, no flush-to-zero, no fused multiply-add and precise floating point.

## What the generator rejects

An entry is rejected as a whole if any reachable pair contains:

- the D or T bits, or a branch or E bit in a delay slot;
- `OPMULA` or `OPMSUB`;
- `FMAND` or any other reader of MAC or status flags;
- `JR`, `JALR` or `BAL`;
- EFU operations, `SQRT`, `RSQRT`, `WAITP` or `MFP`;
- instructions that use the R register.

`make_vu1c.py` stops if a listed entry is rejected. It never emits a partial program.

The three interpreted entries need **`OPMULA`, `OPMSUB` and `FMAND`**. Earlier notes (PERF_001, PERF_002 and PERF_003)
mention only `OPMULA`, because the generator reported the first unsupported instruction it found.

## Compiler requirement

The function is very large: about 230 KB of machine code when optimised. MSVC stops optimising functions of that size
(warning C4883). When 11 entries were added in October, the function grew to 989,264 bytes and the game became
**slower**: 5.49 to 4.61 VSync/s. With `/d2OptimizeHugeFunctions` the same code reached 6.42
([PERF_001](../../analysis/notes/PERF_001_BASELINE.md)).

The root `CMakeLists.txt` applies this option to `recomp/vu1c/*.cpp` in MSVC Release builds. It is an undocumented
compiler option, checked with MSVC 19.44.

## Alternatives not adopted

| Alternative | Reason | Where |
|---|---|---|
| `__forceinline` on the FMAC helpers | Compilation 41.5 → 145.6 s and a larger function; stopped before any game run | [PERF_003](../../analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md) |
| Fast path for exact zeros as well (E1b) | Exact, but slower than `--fast-flags` alone | [PERF_012C](../../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md) |
| One function per entry | Proposed, not implemented | PERF_003 |

## Using the approach in another project

- The **method** transfers: static reachability, a hash of the full image as identity, rollback to an interpreter, and
  a verify mode.
- The **manifest** does not. Offsets, hash and entries belong to this ELF (`SLES_503.58`).
- The **instruction subset** covers what this game's entries need. A program outside it is rejected, not
  mistranslated.
- The generated code depends on the PS2Recomp interpreter's timing model. If that model changes, the generator must
  follow and the full validation must be repeated.
- A game that builds or patches microcode at run time needs a different way to obtain the images.
