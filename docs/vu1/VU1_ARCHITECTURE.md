# VU1 architecture

How the runtime executes VU1 microprograms, and how the optional compiled path stays interchangeable with the
interpreter.

| Version | What this document says about it | Published |
|---|---|---|
| `master` (`fed3860`, 42 PS2Recomp patches) | Everything below, unless a section says otherwise | Yes |
| GPU GS branch, local revision "R5" | Same VU1 code; only the consumer of the GIF packets changes | An earlier stage is on `experiment/gs-vulkan-spike`; R5 itself is not published |
| SIMD prototype | Changes how FMAC instructions are emitted, not this architecture. See [VU1_SIMD_RESEARCH.md](VU1_SIMD_RESEARCH.md) | No |

<!-- AFTER PATCH 44-47: update the commit and patch count; if `experiment/gs-vulkan` is published, link it and drop "R5 itself is not published". -->

Source paths are relative to `ps2xRuntime/src/lib/` in PS2Recomp **with this project's patches applied**
([patches/README.md](../../patches/README.md)). The compiled path comes from patch 19
(`GAMEPLAY_001K_vu1_native_dispatch.patch`) and patch 31 (`PERF_002_vu1_exactflags_signbit.patch`).

## From VIF1 to the GS

*Version: `master`, published.*

```text
VIF1 stream ── MPG ──────────────► VU1 micro memory (16 KiB), code generation counter + 1
            ── UNPACK ───────────► VU1 data memory (16 KiB)
            ── MSCAL/MSCALF/MSCNT ► VU1 callback ──► dispatcher ──► compiled program
                                                          └───────► interpreter
                                                                       │
                                        PATH1 packets (XGKICK) ◄───────┘
                                                   └──► GIF arbiter ──► GS
```

The callback is **synchronous**. The game thread runs the microprogram to its end, then VIF1 decodes its next command
(`ps2_vif1_interpreter.cpp`). `FLUSH`, `FLUSHE` and `FLUSHA` are therefore no-ops: no VU1 program is ever still running
when they are reached. VU1 does not run in parallel with the EE.

A call can start in two ways:
- `MSCAL`/`MSCALF` starts at an address given by the command (*kind 0*).
- `MSCNT` continues from the PC where the previous program stopped (*kind 1*).

Each call has a budget of 65,536 VU1 cycles.

## The interpreter is the reference

*Version: `master`, published. This is the default path.*

`vu/ps2_vu1_core.cpp` runs instruction pairs (one upper, one lower) against a cycle-level scoreboard:
- FMAC results have a latency of 4 cycles. ACC forwarding has a latency of 1.
- Q, P, clip flags, branch-visible VI values and stores have their own queues.
- XGKICK transfers data while the program continues. A second XGKICK waits for the first.
- Arithmetic runs with the host rounding mode set to *toward zero* for the whole program.

"Exact" in these documents means **identical to this interpreter**. It does not mean identical to PS2 hardware. See
[VU1_KNOWN_LIMITATIONS.md](VU1_KNOWN_LIMITATIONS.md).

## The dispatcher

*Version: `master`, published. Off unless `PS2X_VU1_NATIVE` is set.*

`ps2_vu1_native_dispatch.inc` chooses who runs each call:

| `PS2X_VU1_NATIVE` | Behaviour |
|---|---|
| unset | The dispatcher is not used; the original interpreter path runs |
| `interpreter` | Interpreter through the dispatcher, with statistics |
| `native` | Compiled program when one exists, otherwise the interpreter |
| `verify` | The interpreter is authoritative; the compiled program runs on copies and both are compared |

### Choosing a program

A compiled program is identified by three values: the FNV-1a 64 hash of the whole 16 KiB micro memory, the call kind
and the entry PC. The hash is recomputed only when the code generation counter changes. If the game uploads different
microcode, the lookup fails and the interpreter runs. No address-only match is accepted.

An `MSCNT` runs compiled only if the previous call was a compiled call that completed. Otherwise the interpreter may
still hold pipeline state that the compiled program does not know about. These calls are counted as `chainBlocked`.

### Guards and rollback

A compiled program returns one of these results:

| Result | Meaning |
|---|---|
| `Ok` | Completed; its results are used |
| `UnsupportedEntry` | The entry is not in this program |
| `Precondition` | The initial state is outside what the code supports |
| `Budget` | The cycle budget would be exceeded |
| `Fault` | Something the compiled path does not model, such as an unsupported GIF packet |

Before each compiled call the dispatcher saves the VU1 state and the 16 KiB of data memory. PATH1 packets are held in a
buffer. On `Ok` they are submitted in order. On any other result the state and memory are restored, the packets are
dropped, and the interpreter runs the same call from the beginning. A refusal costs time but does not change the
result.

### Going back to the interpreter

When an interpreted `MSCNT` follows a compiled call, the dispatcher first *primes* the interpreter with a zero-cycle
execution, so that its internal queues are clean, and then restores the architectural state. It also keeps the cycle
counter equal to that of an interpreter-only run.

## XGKICK, PATH1 and the GIF

*Version: `master`, published.*

The compiled code models the transfer of an XGKICK over time: one quadword every two cycles, following the GIFtag
chain (PACKED, REGLIST and IMAGE). The transfer is advanced before every VU1 store and before the next XGKICK, so a
program that overwrites a buffer still being sent gives the same packet as the interpreter.

There is one visible difference in **when** the GS receives a packet:

| Route | Packet reaches the GS | Host rounding mode at that time |
|---|---|---|
| Interpreter | During the program | Toward zero |
| Compiled | After the program completes | To nearest (default) |

The packets and their order are the same. The software GS uses host floating point, so its rasterised result can depend
on the route. A capture replayed both ways differed in 352 bytes of VRAM; replaying with the rounding mode ignored
reproduced exactly that difference
([PERF_003](../../analysis/notes/PERF_003_ARCHITECTURE_FEASIBILITY.md)). Compare images only between runs that use the
same VU1 route.

## Observing it

*Version: `master`, published.*

| Variable | Effect |
|---|---|
| `PS2X_VU1_STATS_SEC` | Period of the `[VU1:dispatch]` statistics line (default 5 s) |
| `PS2X_VU1_PATH1_HASH=1` | Hash of every 1,000 PATH1 packets, in all modes |
| `PS2X_VU1_TRACE_CALLS=<n>` | Input and output hashes of the first *n* calls |
| `PS2X_VU1_VERIFY_STRICT=1` | In `verify`, stop with exit code 3 at the first difference |

`noProgram`, `chainBlocked`, `budget`, `fault`, `precondition` and `unsupported` in the statistics line say why calls
were not run compiled.

## Related work: OpenOutbreak

*Version: not implemented in any version of this project.*

[OpenOutbreak](https://github.com/HAB3X/OpenOutbreak), by HAB3X and contributors, solves two of the same problems in a
different way. Their work inspired directions that we are studying:

- **Multithreaded VIF1/VU1 execution.** VIF1 and VU1 run on their own thread, behind an ordered queue. The EE waits only when
  it needs their state ([`render.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/render.cpp)). Here both run synchronously on the game thread, as
  described above.
- **Pipeline-state specialization.** Each block is generated once for every pipeline state that can reach it, so stalls are
  resolved in advance ([`vutranslate.py`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/recomp/vutranslate.py)). Here the compiled code checks register readiness while
  it runs.

The compiled path described in this document is our own earlier work and contains no OpenOutbreak code. See
[ROADMAP.md](../ROADMAP.md#ideas-from-openoutbreak) for what was already planned here and what was inspired by them.

## See also

- [VU1_RECOMPILATION.md](VU1_RECOMPILATION.md): how the compiled programs are produced.
- [VU1_VALIDATION.md](VU1_VALIDATION.md): how equivalence is checked.
- [Tool usage](../../tools/vu1_replay/README.md).
