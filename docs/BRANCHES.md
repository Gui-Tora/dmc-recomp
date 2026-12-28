# Branches

| Branch | Purpose | State |
|---|---|---|
| `master` | Reviewed code. Everything in the documentation refers to it unless stated | Maintained |
| `experiment/xm2` | Source of the XM2 build: Vulkan GS, patch 43, patches 48 to 52 and the block-based VU1 generator | Experimental. Not proposed for merging as a whole |
| `perf/vu1-simd-option` | `--simd` option of the VU1 generator, off by default | Proposed for `master` |
| `experiment/gs-vulkan-spike` | First Vulkan prototype | Historical; replaced by `experiment/xm2` |

Other remote branches belong to pull requests that are already merged.

**Rules**

- `master` changes only through pull requests. Use one topic per branch: `fix/`, `perf/`, `feat/`, `docs/` or `experiment/`.
- An `experiment/` branch may be rewritten or abandoned and has no support. Parts of it move to `master` as separate pull requests, each with its
  own validation.
- No branch contains game files, generated code, checkpoints or programs built from the game.
