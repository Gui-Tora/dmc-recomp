<h1 align="center">dmc-recomp</h1>

<p align="center">
  An experimental static recompilation of <em>Devil May Cry</em> (2001, PlayStation 2)<br>
  to native Windows, built on <a href="https://github.com/ran-j/PS2Recomp">PS2Recomp</a>.
</p>

<p align="center">
  <img alt="Status: experimental gameplay" src="https://img.shields.io/badge/status-experimental%20gameplay-d97706">
  <img alt="Supported executable: PAL SLES_503.58" src="https://img.shields.io/badge/executable-PAL%20SLES__503.58-2e5a88">
  <img alt="Platform: Windows x64" src="https://img.shields.io/badge/platform-Windows%20x64-4a4a4a">
  <a href="LICENSE"><img alt="License: GPL-3.0-only" src="https://img.shields.io/badge/license-GPL--3.0--only-4a4a4a"></a>
</p>

<p align="center">
  <a href="#current-state">Status</a> ·
  <a href="#experimental-progress">Experiments</a> ·
  <a href="#getting-started">Build</a> ·
  <a href="docs/ARCHITECTURE.md">Architecture</a> ·
  <a href="docs/RESEARCH.md">Research</a> ·
  <a href="docs/ROADMAP.md">Roadmap</a> ·
  <a href="CONTRIBUTING.md">Contributing</a>
</p>

---

> **Experimental gameplay milestone (27 December 2026) — PAL-speed gameplay
> demonstrated in tested areas.** An experimental build called XM2 went from
> the menu to the first interior rooms of Mission 1 at an average of
> 50 fields/s, played by hand. It does not show that the game can be completed.
> **[Watch the recording](https://github.com/Gui-Tora/dmc-recomp/releases/tag/xm2-showcase-2026-12-27)** ·
> [Results and limits](docs/MASTER_002.md) ·
> [Source branch](https://github.com/Gui-Tora/dmc-recomp/tree/experiment/xm2)

> **Status of `master`: not playable.** The game boots, plays its opening movies and
> renders its first 3D scenes, but those scenes run at roughly a tenth to a
> fifth of real time, with visible graphical errors and without music or sound
> effects. There is no playable build to download.

## Purpose

The project translates the original PS2 executable to C++ and runs it on a
native runtime that reproduces the console's behaviour. It has two aims:

- **Preserve how the original looks and behaves.** The reference is the 2001
  PS2 release: its geometry, lighting, effects, timing and field-based video
  output. Where the recompilation and the original differ, the difference is
  treated as a defect, not as an opportunity to remaster. This is the goal,
  not a description of the current state.
- **Document how it works.** Every fix is meant to be traceable to evidence:
  the original machine code, observed behaviour in PCSX2, or a reproducible
  test. Refuted hypotheses stay in the record.

## Current state

This table describes `master` with 46 PS2Recomp patches
(December 2026). Work that is not in `master` is listed separately in
[Experimental progress](#experimental-progress).

| Area | State | Detail |
|---|---|---|
| Boot, memory card, language, title, main menu | Working | From a cold boot |
| Opening and attract movies | Working, with defects | About 50 fields/s (PAL speed); some frames show errors; sound needs [optional settings](#optional-and-experimental-features) |
| Office cutscene after NEW GAME | Renders, slow | Characters, set and voice track present; graphical errors |
| First castle area | Partial | Dante can walk, run, jump and land; tested from a local development checkpoint |
| Combat, enemies, wider collision, later missions | Not validated | No claim is made about them |
| Cutscene voice | Working | High-level emulation of the game's sound driver |
| Music and sound effects | Missing | Menus and gameplay are silent |

With `master` there is no smooth session from NEW GAME to gameplay.
Development recordings from 4 December 2026 are attached to the
[footage release](https://github.com/Gui-Tora/dmc-recomp/releases/tag/footage-2026-12-04);
the gameplay clip starts from a checkpoint and uses scripted input.

## Experimental progress

Some work is ahead of `master`. Everything in this section is experimental,
and the three columns are not interchangeable:

- **In `master`**: you can build it from this repository.
- **Public branch**: the code can be read and built, but it is not supported.
- **Local only**: neither the code nor the build is published, so the result
  cannot be reproduced from this repository.

| Work | In `master` | Public branch | Local only |
|---|---|---|---|
| Native (compiled) VU1 programs | Yes, opt-in. 17 entry points; other calls are interpreted | — | — |
| Block-based VU1 generator, all VU1 programs, faster DMA and `UNPACK` | No | [`experiment/xm2`](https://github.com/Gui-Tora/dmc-recomp/tree/experiment/xm2) (XM2). The source was checked; a complete build from a clean clone was not made | The XM2 executable, which contains translated game code |
| SIMD code for VU1 | No | Generator option on [`perf/vu1-simd-option`](https://github.com/Gui-Tora/dmc-recomp/tree/perf/vu1-simd-option) ([data](docs/vu1/VU1_SIMD_RESEARCH.md)) | — |
| Vulkan GS based on paraLLEl-GS | No | [`experiment/gs-vulkan-spike`](https://github.com/Gui-Tora/dmc-recomp/tree/experiment/gs-vulkan-spike), an earlier prototype checked in two scenes from checkpoints. The later revisions R4 and R5 are part of `experiment/xm2` | — |
| From the executable to the first castle area in one session | Not shown at a usable speed. One long run went from a main-menu checkpoint through NEW GAME to the castle, at about 4 fields/s in the office | No | Yes, in recorded sessions (below) |
| Manual control of Dante | First castle area, from a checkpoint | Not checked | Yes, in the same continuous sessions; with XM2 also in the first interior rooms |
| Exploring, picking up an item, inventory | The status menu opens; its pictures are corrected by patches 44 and 45 ([checks](docs/KNOWN_ISSUES.md#recent-corrections)); picking up items has not been validated | Not checked | Yes, in the first exterior area only |
| Corrections to menus, lighting and VU0 random numbers (patches 44–47) | Yes ([checks](docs/KNOWN_ISSUES.md#recent-corrections)) | No | — |

### XM2: PAL speed in the tested areas

On 27 December 2026 the maintainer played XM2 from the executable to the first
interior rooms of Mission 1. The median and the 5th percentile were both
50.0 fields/s. The lowest logged average was 45.3, over 34 seconds that include
the end of a movie; pauses inside movies and loading are not measured. In that
session every VU1 call used compiled code. An automated run of 20 minutes, from
a castle checkpoint, also averaged 50.0. Music and sound effects are missing, movement around stairs is wrong, and
combat, enemies and later missions have not been validated.
[Measurements, checks and limits](docs/MASTER_002.md).

### Earlier sessions in local builds

Between 14 and 25 December 2026 the maintainer played five recorded sessions
of 11 to 15 minutes. Each one started from the executable, without a
checkpoint, and was controlled by hand: memory card check, menu, NEW GAME,
opening movies, office cutscene, castle cutscene and the first exterior area.
There Dante was moved around and the inventory was opened. In at least the
first three sessions a Yellow Orb was also picked up.

- **Builds.** None of these sessions used `master`. All five combined the R5
  Vulkan GS, compiled VU1 with `--fast-flags` and the SIMD prototype. The
  later ones added patches 44 and 45 and diagnostic versions of 46 and 47.
- **Evidence.** The logs show the start from the executable, the route, the
  item and menu data being requested, and a normal exit. The recordings show the
  scenes and menus. Jumping and camera changes were reported by the maintainer
  and are not confirmed by the logs. Logs and recordings contain game
  material and are not published;
  two notes (in Spanish) summarise the sessions with
  [patch 45](analysis/notes/VISUAL_011_GS_IMAGE_BLOCK_ADDRESS.md) and with
  [the diagnostic version of patch 47](analysis/notes/VISUAL_012B_VU0_R_REGISTER.md).
- **Defects.** 3D scenes averaged about 18 to 31 fields/s, depending on the
  section, against 50 for real time. These were manual sessions, not
  benchmarks. In the first one the office voice ended about four minutes
  before the scene did. There was no music and there were no sound effects.
  Item pictures were missing or incomplete until the build with patch 45.
- **Not covered.** Combat, enemy behaviour, damage, the castle interior and
  later missions have not been validated in any build.

These sessions came before XM2. They do not make the game playable, and the
experimental work may never be merged.

## Supported version

Only one executable is supported. Other regions and revisions will not work.

| Field | Value |
|---|---|
| Release | PAL Europe, version 1.02 |
| Executable | `SLES_503.58` |
| SHA-256 | `d0753a6b3b2f00802a50758a872d8cf051725aa31c839aa8894eee30ce58bab4` |
| CRC32 / entry point | `77654AD2` / `0x00100008` |

## Getting started

You need Windows x64, Python 3.11 or later, Git, Visual Studio 2022 with the
C++ x64 tools and a Windows SDK, CMake 3.21 or later, and **your own legally
obtained copy of the game** as a disc image. Extract the executable and
`SYSTEM.CNF` from it into `original/`, keeping their names.

```powershell
python scripts/pipeline.py bootstrap                            # fetch PS2Recomp and apply the patch set
python scripts/pipeline.py tools                                # build the recompiler
python scripts/pipeline.py identify original/SLES_503.58        # print the hashes of your executable
python scripts/pipeline.py prepare --elf original/SLES_503.58   # write the local configuration
python scripts/pipeline.py generate                             # translate the executable to C++
python scripts/pipeline.py build                                # build the native program
```

Then set the run-time configuration for this game and start it:

```powershell
$env:PS2X_CD_IMAGE = 'C:\path\to\your-disc-image.iso'
$env:PS2X_RUNTIME_ARENA_BASE = '0x009FA000'    # memory layout used for this game
$env:PS2X_RUNTIME_ARENA_LIMIT = '0x00ABE000'
$env:DMC_P313_INIT_MODE = 'ownership'          # movie decoding path used in all current tests
$env:DMC_P314_SYNC_REDECODE = '1'
python scripts/pipeline.py run --seconds 600   # stops after the given time
```

These settings are not applied automatically. The game reads its data from the
disc image, and the performance figures below were measured with all five.

The first build compiles about ten thousand generated files. `pipeline.py
build` produces a **Debug** build, which is not suitable for judging speed.
[docs/BUILDING.md](docs/BUILDING.md) covers Release builds, FFmpeg, the
optional compiled VU1 programs, tests and troubleshooting.

## How it works

```mermaid
flowchart LR
    ELF["Your SLES_503.58"] --> REC["PS2Recomp<br/>recompiler"]
    REC --> CPP["Generated C++<br/>(local only)"]
    LOCK["Pinned PS2Recomp<br/>+ patches/"] --> REC
    LOCK --> RT["Native runtime<br/>EE scheduler, DMA, VU1, GS, IOP services"]
    DMC["runtime/<br/>game-specific overrides"] --> EXE
    CPP --> EXE["dmc-recomp.exe"]
    RT --> EXE
```

- Function boundaries come from the symbol table of the executable itself.
- PS2Recomp is pinned to one commit. General changes to it are 46 ordered
  patches in [`patches/`](patches/README.md), and the setup step verifies
  that they reproduce a recorded commit exactly.
- Code specific to this game lives in [`runtime/`](runtime/) and only applies
  to the executable identified above.
- Generated C++ is never committed or edited by hand.

More in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Performance

PAL runs at 50 fields per second. With `master`, movies reach it and 3D scenes
do not. The XM2 experiment [reaches it in the tested areas](docs/MASTER_002.md).

| Scene | Default GS (synchronous) | Optional asynchronous GS |
|---|---|---|
| Opening menu and movie | 50 fields/s | 50 fields/s |
| Office cutscene | 6.6–6.7 | 10.8–11.0 |
| Castle, entrance cutscene | 5.1–5.3 | 8.0–8.9 |
| Castle, start of player control | 4.7–5.0 | 7.3–8.2 |

*Measured on 4 December 2026 at commit `a635f7b` (42 patches), two runs each,
in a Release build on one 8-core laptop, with compiled VU1 programs enabled and 50 Hz forced.
Interpreted VU1 is slower.*

**These figures predate patch 47**, which changes the effects drawn in these
scenes. They are not the speed of the current `master`. In diagnostic runs with
the synchronous software GS, the patch lowered the first castle area from 7.0 to
about 4.1 fields per second, and the castle gate scene from 7.7 to about 1.5.
The cause has not been isolated, and a new baseline has not been measured. See
[Performance](docs/PERFORMANCE.md#slowdown-observed-with-patch-47).

These figures do not apply to the experimental Vulkan and VU1 builds, which are
documented separately.

The limit is the CPU. Software rasterisation of the Graphics Synthesizer (GS)
and execution of Vector Unit 1 (VU1) take most of each field, while the
recompiled game code takes only a few milliseconds. See
[docs/PERFORMANCE.md](docs/PERFORMANCE.md) and
[docs/vu1/VU1_PERFORMANCE.md](docs/vu1/VU1_PERFORMANCE.md).

## Optional and experimental features

Everything below is **off by default** and comes on top of the settings in
[Getting started](#getting-started).

| Feature | How to enable | Status |
|---|---|---|
| Compiled VU1 programs | Generate them locally, then `PS2X_VU1_NATIVE=native` | Optional; compared call by call with the interpreter in two scenes |
| Faster VU1 flag computation | `make_vu1c.py --fast-flags` | Optional; same comparison, no differences found |
| PAL 50 Hz timing | `PS2X_SCHED_VIDEO_PROFILE=auto` | Experimental |
| Limit on catch-up after slow scenes | `PS2X_SCHED_MAX_HOST_LAG_MS=50` | Experimental |
| Movie sound | `PS2X_IOP_HEAP_ALIAS=0x00020000:0x00080000` and `PS2X_SD_ADMA=1` | Experimental; both are required |
| Asynchronous GS | `DMC_GS_ASYNC=1` | Experimental |
| GPU rendering (Vulkan) | Not available in `master` | See [Experimental progress](#experimental-progress) |

Without the 50 Hz option the runtime keeps a 60 Hz schedule, even though this
version of the game is PAL.

## Known limitations

- With `master`, 3D scenes are far below real time.
- Music and sound effects are not implemented.
- Enemy behaviour, damage and combat depend on the VU0 random numbers corrected
  by patch 47 and have not been validated.
- 15 game functions are still replaced by diagnostic stand-ins that return
  zero.
- The picture is not stretched to 4:3.
- Only one machine configuration has been used for development and testing.

The maintained list, with the checks made on the recent menu, lighting
and effect corrections, is in [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md).

## Documentation

| If you want to… | Read |
|---|---|
| Build and run the project | [docs/BUILDING.md](docs/BUILDING.md) |
| Understand the design | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| Follow the VU1 work | [docs/vu1/VU1_ARCHITECTURE.md](docs/vu1/VU1_ARCHITECTURE.md) |
| Read the investigations | [docs/RESEARCH.md](docs/RESEARCH.md); the original notes in [`analysis/notes/`](analysis/notes/RESEARCH_INDEX.md) are mostly in Spanish |
| See the XM2 results | [docs/MASTER_002.md](docs/MASTER_002.md) |
| Know what each branch is for | [docs/BRANCHES.md](docs/BRANCHES.md) |
| See what is planned | [docs/ROADMAP.md](docs/ROADMAP.md) |
| See what changed | [CHANGELOG.md](CHANGELOG.md) |

## Contributing

Reports, reviews and research are welcome, not only code. Useful areas are
comparisons with the original game, GS and VU accuracy, the sound driver, and
builds on other hardware. Read [CONTRIBUTING.md](CONTRIBUTING.md) and
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md), then
[open an issue](https://github.com/Gui-Tora/dmc-recomp/issues) before starting
something large.

Please never attach game files, generated code, memory dumps or checkpoints.

Development is AI-assisted. AI output is not accepted as evidence: findings
have to rest on the original code, observed behaviour or a reproducible test.

## Legal

This repository contains no game data: no executable, disc image, BIOS,
assets, generated code or binaries built from them. Releases are source-only
or development recordings.

Original code is licensed under the GNU General Public License v3.0 only
([LICENSE](LICENSE)). PS2Recomp and other third-party components keep their
own licenses.

*Devil May Cry* and its related trademarks and assets belong to their
respective owners. This is an independent project, not affiliated with or
endorsed by them.

## Acknowledgements

- [PS2Recomp](https://github.com/ran-j/PS2Recomp), the recompiler and runtime
  this project builds on.
- [PCSX2](https://github.com/PCSX2/pcsx2), used as the reference for original
  behaviour.
- [HAB3X](https://github.com/HAB3X) and the
  [OpenOutbreak](https://github.com/HAB3X/OpenOutbreak) contributors. Their
  research and implementation of multithreaded VIF1/VU1 execution,
  pipeline-state specialization, VIF1/VU1 workload recording and replay, and
  differential validation of HLE functions have inspired several directions in
  our ongoing research. Those directions are under study: none is implemented
  here yet, and no OpenOutbreak code is used. The
  [roadmap](docs/ROADMAP.md#ideas-from-openoutbreak) links their sources and
  separates their ideas from our earlier work.
