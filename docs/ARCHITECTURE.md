# Architecture

Describes `master` with 46 PS2Recomp patches. Names of files under `vendor/PS2Recomp` refer to the patched checkout that
`pipeline.py bootstrap` creates.

## Overview

```mermaid
flowchart LR
    ELF["Your SLES_503.58"] --> REC["ps2_recomp"]
    CFG["recomp/symtabfirst.toml"] --> REC
    REC --> GEN["Generated C++<br/>(local only)"]
    ELF --> VGEN["make_vu1c.py<br/>(optional)"]
    VGEN --> VU1C["Compiled VU1 programs<br/>(local only)"]
    GEN --> EXE["dmc-recomp.exe"]
    VU1C --> EXE
    RT["Patched PS2Recomp runtime"] --> EXE
    DMC["runtime/dmc_overrides.cpp"] --> EXE
    ISO["Your disc image"] --> EXE
```

The game's main-processor (EE) code is translated to C++ ahead of time. Everything around it is provided by a native
runtime: some hardware is emulated, and some of the console's software is replaced by high-level emulation (HLE).

## Repository layout

| Path | Contents |
|---|---|
| `upstream.lock.json` | Pinned PS2Recomp commit, ordered patches with their SHA-256, and the commit they must produce |
| `patches/` | General changes to PS2Recomp, one file each, documented in [`patches/README.md`](../patches/README.md) |
| `runtime/` | Code specific to this game |
| `recomp/` | Recompiler configuration; the generated folders are ignored by Git |
| `scripts/pipeline.py` | Bootstrap, identify, prepare, generate, build and run |
| `tools/vu1_replay/` | Generator of compiled VU1 programs and its bench |
| `tools/gs_replay/` | Capture and replay bench for the software GS |
| `analysis/notes/` | Research notes |
| `vendor/` | Local PS2Recomp checkout, not versioned |

Three kinds of change are kept apart: generated code is never edited, game-specific code goes in `runtime/`, and
general runtime or recompiler changes become patches.

## Recompilation

- **Function boundaries come from the executable's own symbol table.** An earlier configuration used boundaries
  exported from Ghidra and produced overlapping and oversized functions. The comparison is in
  [SYMTAB_BASELINE_PROMOTION](../analysis/notes/SYMTAB_BASELINE_PROMOTION.md).
- **Identity is checked.** Game overrides apply only when the name, entry point and CRC32 match, and the pipeline
  records the SHA-256.
- **SDK functions** known to PS2Recomp are bound to native handlers instead of being translated.
- **15 functions are replaced by stand-ins that return zero** (`ret0`). Most are vector-math helpers. They date from
  an early build problem and are diagnostic, not a design choice; their status is tracked in
  [GAMEPLAY_001_RET0_RESTORATION_STATUS](../analysis/notes/GAMEPLAY_001_RET0_RESTORATION_STATUS.md).

## Runtime

### EE scheduler and time

`EeScheduler` runs the game's threads, interrupts, callbacks and vertical blanks. Guest time advances with executed
work and is paced against the host clock. By default VBlank runs at 60 Hz. The optional PAL profile follows the video
mode the game declares (50 Hz), and another option bounds how far guest time may lag behind the host before the
runtime stops catching up. See [SCHED_PAL](../analysis/notes/SCHED_PAL_VIDEO_PROFILE.md) and
[SCHED_DEBT](../analysis/notes/SCHED_DEBT_HOST_LAG.md).

### DMA, VIF and GIF

DMA source chains are walked completely, with cycle detection. VIF1 unpacks data for VU1 and starts its programs; GIF
packets carry drawing commands to the GS.

### VU0 and VU1

Macro-mode VU0 instructions are part of the EE code and are translated with it. The random register R belongs to VU0, so
all game threads share it.

VU1 runs separate microprograms. The reference is an interpreter. Optionally, programs compiled ahead of time replace
it: at `fed3860` they cover 17 entry points of one microcode image, and any other call is interpreted. The *verify* mode
runs both and compares them. Details:
[VU1_ARCHITECTURE](vu1/VU1_ARCHITECTURE.md), [VU1_RECOMPILATION](vu1/VU1_RECOMPILATION.md) and
[VU1_VALIDATION](vu1/VU1_VALIDATION.md).

### Graphics Synthesizer

`GSCpuBackend` rasterises on the CPU into an emulated video memory. The host GPU only shows the finished picture. By
default drawing happens on the game thread. With `DMC_GS_ASYNC=1` the same rasteriser runs on a second thread behind a
bounded queue, at the cost of one or two VBlanks of latency.

Presentation combines both display circuits from their registers. The picture keeps the proportions of its buffer and
is not stretched to 4:3.

### IPU and movies

Movies are demultiplexed by an HLE of the game's MPEG library and decoded with FFmpeg. The image-processing unit (IPU)
itself is emulated for the subset of commands the game uses for movie textures.

### IOP services

The I/O processor and its modules (IRX files) are **not** executed. Their remote calls are answered by native services
in `ps2xIOP`:

| Service | Scope |
|---|---|
| CDMODULE | Disc reads, resource loading (plain copies with modes 0, 1 and 5, and item reads through function 7) and movie streaming |
| TSNDDRVM | Streamed cutscene voice (XAG): state, volume and fades. Music and sound effects are not implemented |
| libsd | Movie sound output through SPU2 ADMA, optional |

Active audio streams go through a mixer clocked by guest time.

### Checkpoints

A `.dmck` file stores guest memory and the state of each subsystem so that development can resume from a given point.
It can only be taken when the scheduler reaches a safe point, and its compatibility identity is independent of the
executable build. A checkpoint also preserves mistakes made by the build that wrote it, so fixes have to be confirmed
from a cold boot or a new checkpoint.
Checkpoints written before patch 47 may not hold a valid VU0 random register.

## Reproducibility

`bootstrap` rebuilds the patched PS2Recomp tree deterministically: same baseline, same patches, same resulting commit.
Generated code is produced locally from your executable, the configuration and that tree. Compiled programs are not
guaranteed to be identical bit for bit; see [BUILDING.md](BUILDING.md#downloads).

## Not in `master`

The branch [`experiment/xm2`](https://github.com/Gui-Tora/dmc-recomp/tree/experiment/xm2) adds an experimental GPU backend for the GS, based on
paraLLEl-GS, a block-based VU1 generator and faster DMA and `UNPACK` paths. It is described there and in
[MASTER_002.md](MASTER_002.md), not here. Other branches are listed in [BRANCHES.md](BRANCHES.md).
