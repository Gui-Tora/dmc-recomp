# Building and running XM2

This branch holds the source of the experimental XM2 build. Results, checks and known defects are in
[MASTER_002.md](https://github.com/Gui-Tora/dmc-recomp/blob/70c13400e7efad69978aeb7074a1bbf2f2c6ed00/docs/MASTER_002.md).
It is not `master`, it is not supported, and other documents of this branch describe `master` as it was when the branch started.

> **State.** The patched PS2Recomp sources were compared with those compiled for XM2: they are equal except for two comments. The VU1
> generator was checked against the files compiled for XM2. On 28 December 2026 the runtime
> sources changed by patches 48 to 52 and the twelve VU1 units were compiled from this branch and linked with the remaining objects of XM2. From a
> castle checkpoint, 98,785 VU1 calls equalled the interpreter's, and a one-minute run stayed at 50.0 fields/s.
> **A complete build from a clean clone has not been made.** The steps below
> come from the scripts and from the incremental builds used during development.

## What this branch adds to `master`

| Part | Where |
|---|---|
| Vulkan GS based on paraLLEl-GS, with 12 Granite frame contexts | `runtime/dmc_gs_pgs.*`, `runtime/dmc_pgs_*`, `scripts/fetch_parallel_gs.py`; [status note](../analysis/notes/GPU_GS_MIGRATION_STATUS.md) |
| Patch 43: origin of each GIF packet | [`patches/README.md`](../patches/README.md) |
| Patches 48 to 52: VU1 memory copy, VU1 program lookup by region, DMA chains, `UNPACK`, window refresh rate | [`patches/README.md`](../patches/README.md) |
| Block-based VU1 generator and its random differential test | [`tools/vu1_replay/fast/`](../tools/vu1_replay/fast/README.md) |
| `--simd` option of the previous generator. XM2 does not need it | [`vu1_simd.py`](../tools/vu1_replay/vu1_simd.py) |

## Requirements

Those of [BUILDING.md](BUILDING.md#requirements), plus a GPU and driver with Vulkan 1.3 and a processor with AVX2.

## Steps

1. Follow steps 1 to 6 of [BUILDING.md](BUILDING.md#step-by-step) up to the generated code. The EE code is the same as in `master`,
   because patches 43 and 48 to 52 do not change the recompiler.
2. Fetch the pinned Vulkan sources: `python scripts/fetch_parallel_gs.py <folder>`.
3. Generate the VU1 programs from your executable: `python tools/vu1_replay/fast/make_vu1_fast.py`. The folder `recomp/vu1c` must not contain files written by
   `make_vu1c.py`.
4. Configure the Release build of [BUILDING.md](BUILDING.md#release-build) with FFmpeg and add
   `-DDMC_ENABLE_PGS=ON -DDMC_PGS_SOURCE_DIR=<folder>`.

## Settings used for the milestone

| Variable | Value |
|---|---|
| `PS2X_CD_IMAGE` | Your disc image |
| `PS2X_RUNTIME_ARENA_BASE` / `PS2X_RUNTIME_ARENA_LIMIT` | `0x009FA000` / `0x00ABE000` |
| `DMC_P313_INIT_MODE`, `DMC_P314_SYNC_REDECODE` | `ownership`, `1` |
| `DMC_GS_BACKEND` | `pgs` |
| `PS2X_VU1_NATIVE` | `native` |
| `PS2X_SCHED_VBLANK_HZ`, `PS2X_SCHED_MAX_HOST_LAG_MS` | `50`, `50` |
| `PS2X_IOP_HEAP_ALIAS`, `PS2X_SD_ADMA` | `0x00020000:0x00080000`, `1` |
| `PS2X_WINDOW_FPS` | `240` |

The first run is slower and pauses while the driver compiles shaders.

## Before any of this reaches `master`

- Build from a clean clone and repeat the comparisons with that build.
- Move the table of VU1 programs out of patch 49 and into the generated code.
- Run the Vulkan validation layers, and add project tests for patches 48 to 52.
- Validate combat, sound and later areas.
