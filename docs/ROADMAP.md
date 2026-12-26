# Roadmap

Direction of the project, without dates or promises. The aim is to reproduce the original PAL release faithfully, and
to document how that was achieved.

Reviewed with 45 PS2Recomp patches in `master`.

## Decided

- **Publish the pending correction** of the VU0 random register, described in
  [KNOWN_ISSUES.md](KNOWN_ISSUES.md#defects-with-a-fix-that-is-not-published-yet).
  <!-- AFTER PATCH 47: delete this item. -->
- **Measure a new performance baseline** once that correction is merged, because it changes the scenes.
- **Keep the reference paths.** The VU1 interpreter and the software GS stay available to validate faster versions.
- **Keep experimental features opt-in** until they are validated.

## Under study

Possible directions. None is a commitment, and any of them may be dropped.

| Topic | Question |
|---|---|
| Split GIF packets | How should the software GS front end keep an unfinished tag, and what does the lost castle texture affect? |
| Open GS issues | Causes of GS-1, GS-2, GS-3 and GS-5 |
| Sound effects | Answer the driver's port-state query, whose cause is known, and find out what else is missing |
| Music | What does the rest of the sound driver need? |
| GPU rendering of the GS | Can a paraLLEl-GS backend be accurate and stable enough for this game? The prototype cannot save checkpoints and lacks some GS operations |
| Faster VU1 code | Is SIMD code worth its extra size and maintenance? |
| VU1 pipeline stalls | How many stall checks can be resolved while generating the code, and how many pipeline states would that need? |
| VIF1 and VU1 on their own thread | What does the game need from VIF1 and VU1 during a field, how would interrupts and checkpoints work, and can the result stay deterministic? |
| VIF1 and VU1 recording and replay | Can both be measured and compared without running the game? |
| HLE checks | Can more HLE functions be compared automatically with the game's own translated code? |
| Faster software GS | How much is gained by testing depth earlier and filling flat sprites directly? |
| PS2Recomp upgrade | Several local patches overlap with later upstream work. Updating the pinned commit would be a phase of its own, with full revalidation |
| `ret0` stand-ins | Which of the 15 functions can run their translated code? |
| PAL timing by default | Is the 50 Hz profile ready to replace the 60 Hz schedule? |
| Clean-clone build | Make `pipeline.py` work without workarounds, set the required variables and offer a Release build |

## Ideas from OpenOutbreak

[OpenOutbreak](https://github.com/HAB3X/OpenOutbreak), by HAB3X and contributors, is a native port of another PS2 game with
its own recompiler and runtime. We studied commit `ed4ab049` and thank its authors for publishing their work. **Nothing in
this table is implemented in this project, and no OpenOutbreak code has been reused.**

| Topic | Their work | Our earlier work | What it inspired |
|---|---|---|---|
| VIF1 and VU1 on their own thread | [`render.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/render.cpp), [measurements](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/docs/PERFORMANCE.md) | Already considered as a later redesign ([PERF_012C](../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md)); never designed or tried | A concrete design to examine: an ordered queue, with waits only where the EE needs VIF1 or VU1 state |
| Pipeline-state specialization | [`vutranslate.py`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/recomp/vutranslate.py), [`vu1jit.h`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/hw/ee/vu1jit.h) | Computing stalls in advance was already listed (PERF_012C, "E3"); not started | Generating a block once for each pipeline state that reaches it |
| VIF1 and VU1 recording and replay | [`vu1record.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/vu1record.cpp) | [`vu1_replay`](../tools/vu1_replay/README.md) replays single VU1 calls; `gs_replay` replays GS commands | Recording the whole VIF1 and VU1 stream, so that both are measured together |
| Differential validation of HLE functions | [`cpu.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/cpu.cpp) | A comparison mode made for one group of functions ([GAMEPLAY_001G](../analysis/notes/GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md)) | A general comparison for functions that only change registers and main memory |

Their measurements come from another game and another machine. They do not predict a gain here.

## Not planned

- Distributing the game, its assets, generated code or programs built from it.
- Enhancements that change how the original looks, while differences from the original remain unexplained.
- Support for other regions or revisions.
