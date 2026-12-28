# Known issues

State of `master` with 46 PS2Recomp patches. **The game is not playable.** Problems of VU1 itself are in
[vu1/VU1_KNOWN_LIMITATIONS.md](vu1/VU1_KNOWN_LIMITATIONS.md).

The experimental XM2 build has its own list of defects and limits in [MASTER_002.md](MASTER_002.md#known-defects-and-limits).

## Recent corrections

The causes below are fixed in `master`. Before integration they were checked in test builds that also contained the
experimental patch 43, so the last column states separately what is known for the software GS of `master`.

| Patches | Corrects | Checked in test builds | Software GS |
|---|---|---|---|
| 44, 45 | Missing or wrong names, icons and item pictures in the status menu; CAPCOM logo; memory card loading screen | Resource loads match the original running in PCSX2. The menu, the logo and the loading screen were seen complete | Checked on 26 December 2026: the item menu and the Vital Star and Amulet pictures are complete in English and Spanish. In a captured frame the Vital Star and its palette are equal to the disc data. The same script on the 42-patch version shows the defect |
| 46 | Characters and objects too bright near lights that should not reach them | Faces, hair, sword and overall lighting in the office cutscene agree with a PCSX2 recording. Dante's coat is still 12–39 % lighter than in PCSX2, on almost black values; the cause is unknown. Vulkan GS only | Checked on 26 December 2026: with the patch, Dante and Trish are close to PCSX2 in three frames of the office cutscene; without it their faces are 7 to 9 times too bright |
| 47 | Fire, smoke, sparks and dust missing or wrong | Effects of the office cutscene and the castle gate agree closely with a PCSX2 recording (fire brightness ×1.0–1.3). Vulkan GS only | Checked on 26 December 2026 with exactly these patches: explosion, fire and smoke appear, the fire is close to PCSX2 (brightness ×1.2 to ×1.4 in one frame), and the castle gate follows the same sequence as in the Vulkan reference. The random sequence continues correctly after loading a checkpoint |

Not checked: the game-over, save, mission-end and results screens, the contents of a map, and effects without a
reference recording, such as torches and weapon effects. Enemy behaviour, damage and combat also use the corrected random
numbers and have not been validated.

## Playability

- With `master` there is no smooth session from NEW GAME to gameplay. 3D scenes run at roughly a fifth of real time or less; see
  [PERFORMANCE.md](PERFORMANCE.md).
- Player control has been tested only in the first castle area, mostly from development checkpoints: walking, running,
  jumping and landing. Unpublished experimental builds have been played from the executable to the first exterior
  area, including one item pick-up and the inventory, and the XM2 build also reached the first interior rooms of Mission 1; see
  [Experimental progress](../README.md#experimental-progress).
- Combat, enemies, wider collision, later missions and the ending have **not** been validated.

## Graphics

| Issue | State |
|---|---|
| The software GS front end does not remember an unfinished GIF tag. When image data arrives in a separate packet, the upload is lost and the pixels are read as commands. This happens once per field in the castle, with a 256×256 texture | Open; cause confirmed in the code. Its visible effect has not been demonstrated |
| The sea in the castle area shows corrupted blocks (GS-5) | Open, cause unknown |
| Depth values are not limited to the maximum of 16- and 24-bit formats (GS-1) | Open; unknown whether the game depends on it |
| Destination alpha test on 24-bit framebuffers differs from PCSX2 (GS-2) | Open; unknown whether the game uses it |
| The depth-test fix of patch 32 lacks a visual comparison with PCSX2 (GS-3) | Open |
| Some movie frames show errors, for example when the opening movie starts | Open |
| The picture keeps its buffer proportions and is not stretched to 4:3 | Known limit |

GS-1 to GS-5 are described in [PERF_003_GS_OPEN_ISSUES](../analysis/notes/PERF_003_GS_OPEN_ISSUES.md). GS-4 was fixed by
patch 34. BLOCKER_004, the investigation of movie video, is still formally open in
[its note](../analysis/notes/BLOCKER_004_pss_video_output.md) although movies now play.

## Audio

- **No music and no sound effects.** The emulation of the game's sound driver covers only the streamed cutscene voice.
  One cause is known: a driver query about port states is answered with 0, so the game discards the player's footsteps
  before they reach the driver
  ([note](../analysis/notes/AUDIO_002_SDRGETSTATE_PORT_STATES.md)). The fix is not implemented.
- Movie sound needs two optional settings; see [BUILDING.md](BUILDING.md#optional-run-time-settings).
- The header of a recorded WAV file is rewritten every 50 fields, so it can lag behind the data if the process is
  killed.

## Emulation accuracy

- 15 game functions are still replaced by stand-ins that return zero.
- Some VU0 arithmetic differs from PCSX2 in edge cases, such as saturation. Six `InterpNode` cases with 0/0 are known.
- Disc module: only the request modes seen in this game are implemented, and sound-effect data is modelled but never
  played.
- Sound driver: other queries are not implemented and return the default answer.
- Without `PS2X_SCHED_VIDEO_PROFILE=auto` the runtime uses 60 Hz although this version of the game is PAL.
- The optional limit on host lag was tuned on a single machine.

## Asynchronous GS

`DMC_GS_ASYNC=1` is experimental. It adds one or two VBlanks of latency. Attacking and pausing have not been
validated with it, and it has not been checked with a formal race detector.

## Checkpoints

- They are a development tool, not a save system. Saving is refused when the machine is not at a safe point.
- Resources loaded wrongly before patches 44 and 45 stay wrong in files saved by those builds.
- Files from before patches 26–27 keep the old display setup and look worse; create a new one from a cold boot.
- Files from before patch 42 do not store the video mode. Use `PS2X_SCHED_VBLANK_HZ=50` with them.
- Executables from before patch 42 reject files saved by newer ones.
- Files from before patch 47 may not hold a valid VU0 random register. A warning is printed when it has its initial value.
  That value is also correct before the game sets its seed, so the warning alone does not prove that a file is bad.

## Build and platform

- `pipeline.py` builds only the Debug configuration.
- Single-configuration Release builds, such as plain Ninja, enable `/fp:fast` and `/arch:AVX2` for the whole program,
  including compiled VU1 code. The proofs that this code is exact do not cover those options. Follow
  [BUILDING.md](BUILDING.md#release-build).
- Only Windows 11 x64 with Visual Studio 2022, and only the executable listed in
  [BUILDING.md](BUILDING.md#requirements), have been tested.
- `ps2x_tests` has 8 known failures when built with Visual Studio and 10 with Ninja; see [BUILDING.md](BUILDING.md#tests).

## Reporting

See [CONTRIBUTING.md](../CONTRIBUTING.md#reporting-a-problem).
