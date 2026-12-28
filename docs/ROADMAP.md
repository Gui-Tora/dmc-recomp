# Roadmap

Direction of the project, without dates or promises. The aim is to reproduce the original PAL release faithfully, and
to document how that was achieved.

Reviewed with 46 PS2Recomp patches in `master`.

## Decided

- **Measure a new performance baseline for `master`**, because patch 47 changes the scenes and its published figures predate it.
- **Extend the XM2 validation** to combat, sound, movement around stairs and later areas before proposing parts of it for `master`
  ([MASTER_002.md](MASTER_002.md)).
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
| GPU rendering of the GS | Can a paraLLEl-GS backend be accurate and stable enough for this game? XM2 uses it at full speed in the tested areas, but it cannot save checkpoints and lacks some GS operations |
| Faster VU1 code | How should the block-based generator of XM2 be integrated? Its program table must leave the PS2Recomp patches first |
| VIF1 and VU1 on their own thread | Not a priority: the fast VU1 code takes about 2.5 ms per field, so a thread would gain little. Such a thread has not been tried |
| VIF1 and VU1 recording and replay | Can both be measured and compared without running the game? |
| HLE checks | Can more HLE functions be compared automatically with the game's own translated code? |
| Faster software GS | How much is gained by testing depth earlier and filling flat sprites directly? |
| PS2Recomp upgrade | Several local patches overlap with later upstream work. Updating the pinned commit would be a phase of its own, with full revalidation |
| `ret0` stand-ins | Which of the 15 functions can run their translated code? |
| PAL timing by default | Is the 50 Hz profile ready to replace the 60 Hz schedule? |
| Clean-clone build | Make `pipeline.py` work without workarounds, set the required variables and offer a Release build |

## Ideas from OpenOutbreak

[OpenOutbreak](https://github.com/HAB3X/OpenOutbreak), by HAB3X and contributors, is a native port of another PS2 game with
its own recompiler and runtime. We studied commit `ed4ab049` and thank its authors for publishing their work. **No OpenOutbreak code
has been reused.** In `master`, nothing in this table is implemented. The VU1 generator of `experiment/xm2` resolves stalls while
generating, with its own design.

| Topic | Their work | Our earlier work | What it inspired |
|---|---|---|---|
| VIF1 and VU1 on their own thread | [`render.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/render.cpp), [measurements](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/docs/PERFORMANCE.md) | Already considered as a later redesign ([PERF_012C](../analysis/notes/PERF_012C_VU1_FAST_FLAGS.md)); never designed or tried | A concrete design to examine: an ordered queue, with waits only where the EE needs VIF1 or VU1 state |
| Pipeline-state specialization | [`vutranslate.py`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/recomp/vutranslate.py), [`vu1jit.h`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/hw/ee/vu1jit.h) | Computing stalls in advance was already listed (PERF_012C, "E3"); now done in the generator of `experiment/xm2` | Generating a block once for each pipeline state that reaches it |
| VIF1 and VU1 recording and replay | [`vu1record.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/vu1record.cpp) | [`vu1_replay`](../tools/vu1_replay/README.md) replays single VU1 calls; `gs_replay` replays GS commands | Recording the whole VIF1 and VU1 stream, so that both are measured together |
| Differential validation of HLE functions | [`cpu.cpp`](https://github.com/HAB3X/OpenOutbreak/blob/ed4ab049519d4894bef40973e6b9010436a6d628/ps2-native-runtime/runtime/src/cpu.cpp) | A comparison mode made for one group of functions ([GAMEPLAY_001G](../analysis/notes/GAMEPLAY_001G_CDMODULE_AND_RET0_SHADOW.md)) | A general comparison for functions that only change registers and main memory |

Their measurements come from another game and another machine. They do not predict a gain here.

## Not planned

- Distributing the game, its assets, generated code or programs built from it.
- Enhancements that change how the original looks, while differences from the original remain unexplained.
- Support for other regions or revisions.
