# Building and running

Applies to the revision that contains this page: PS2Recomp `14b1e5cb` plus 45 patches (`patched_commit` `c0fe8e9e`).
If your clone is older, read [Older clones](#older-clones) first.

`bootstrap`, `identify`, `prepare` and `make_vu1c.py` were run in a clean clone, with a local copy of PS2Recomp instead
of the network. The other steps were checked against the scripts and CMake files. The whole sequence has **not** been
built from a clean clone.
<!-- AFTER PATCH 47: update the patch count. Patch 47 changes the recompiler itself, so `tools`, `prepare`, `generate` and `build` must be repeated. -->

Nothing here gives you a playable game. See [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

## Requirements

| Requirement | Notes |
|---|---|
| Windows x64 | Only Windows 11 x64 has been tested |
| Visual Studio 2022, C++ x64 tools and a Windows SDK | `pipeline.py` uses the *Visual Studio 17 2022* generator |
| CMake | 3.21 or later; 3.22 for `tools/gs_replay`. `pipeline.py` also finds the copy bundled with Visual Studio; for the `cmake` commands on this page it must be in `PATH`, as in the *Developer PowerShell for VS 2022* |
| Python | 3.11 or later, standard library only |
| Git and network access | See [Downloads](#downloads) |
| Your own disc image of the game | PAL Europe, `SLES_503.58`, version 1.02 |

Only this executable is supported:

| Field | Value |
|---|---|
| SHA-256 | `d0753a6b3b2f00802a50758a872d8cf051725aa31c839aa8894eee30ce58bab4` |
| CRC32 | `77654AD2` |
| Entry point | `0x00100008` |

**Choose the location of the clone carefully:**

- **Short.** CMake fetches nested third-party repositories, and deep paths can exceed the Windows path limit.
- **Only ASCII characters.** The recompiler cannot open an executable whose path has accented letters, although
  `prepare` accepts it. Spaces are not a problem for the recompiler.

**Time and space.** A full Release build of the game took about three and a half hours on one 16-thread machine, with
Ninja Multi-Config, two to four compiler processes and little free memory. The Visual Studio generator has not been timed. A single compiler process can use more than 700 MB for the
generated code. The optional compiled VU1 file needs more: about 1.5–2 GB, or about 4 GB with `--fast-flags`. The Debug
build of step 5 has not been timed. Allow about 10 GB of free disk space for both builds.

## Step by step

Run every command from the root of the repository. `pipeline.py` prints its messages in Spanish and writes logs to
`logs/`.

### 1. Add your game files

Extract `SLES_503.58` and `SYSTEM.CNF` from your disc image into `original/`, keeping their names. Git ignores
everything in that folder except its README. Keep the disc image too: the program reads game data from it at run time.

### 2. Fetch and patch PS2Recomp, then build the recompiler

```powershell
python scripts/pipeline.py bootstrap
python scripts/pipeline.py tools
```

`bootstrap` clones PS2Recomp and its wiki into `vendor/`, checks the SHA-256 of every patch, applies them in order and
requires the result to match `patched_commit` in `upstream.lock.json`. It accepts an existing checkout only if it is
clean and at the baseline or patched commit. If a first clone was interrupted, delete the incomplete
`vendor/PS2Recomp` and run it again.

### 3. Identify the executable

```powershell
python scripts/pipeline.py identify original/SLES_503.58
```

Compare the output with the table above. Stop if it differs.

### 4. Prepare the configuration

```powershell
python scripts/pipeline.py prepare --elf original/SLES_503.58
```

`prepare` writes `recomp/config.toml` and selects a new, empty output folder,
`recomp/generated/<sha256>/<timestamp>`. It compares your executable with the one named in the template,
`original/SLES_503.58`, so the file must be there even if you pass another path to `--elf`.

If it fails looking for `recomp\original\SLES_503.58`, see [Older clones](#older-clones).

### 5. Generate and build

```powershell
python scripts/pipeline.py generate
python scripts/pipeline.py build
```

`generate` refuses to write into a folder that is not empty; run `prepare` again to get a new one. It produces about
10,000 C++ files, so the first build is long.

`build` produces a **Debug** program, in a build folder that Git ignores. It is useful to check that everything works,
but not to judge speed. Use a [Release build](#release-build) for that.

### 6. Run

Set the run-time configuration for this game first. None of it is applied automatically.

```powershell
$env:PS2X_CD_IMAGE = 'C:\path\to\your-disc-image.iso'
$env:PS2X_RUNTIME_ARENA_BASE = '0x009FA000'
$env:PS2X_RUNTIME_ARENA_LIMIT = '0x00ABE000'
$env:DMC_P313_INIT_MODE = 'ownership'
$env:DMC_P314_SYNC_REDECODE = '1'
python scripts/pipeline.py run --seconds 600
```

| Variable | Why it is needed |
|---|---|
| `PS2X_CD_IMAGE` | Disc image the game reads its data from |
| `PS2X_RUNTIME_ARENA_BASE`, `PS2X_RUNTIME_ARENA_LIMIT` | Place the runtime's own guest memory away from the game's heap; without them the runtime reports that this memory is unavailable |
| `DMC_P313_INIT_MODE`, `DMC_P314_SYNC_REDECODE` | Movie decoding path used in the validated runs. The code defaults are different |

`run` stops the program after the given time, **60 seconds by default**, and reports that as an error. The program
inherits every variable in your shell, so clear old `PS2X_*` and `DMC_*` values between experiments.

**Controls.** A gamepad (a DualSense has been tested in menus), or the keyboard:

| Keys | Button |
|---|---|
| Arrows or WASD | D-pad |
| X or Space / C or Esc / Z / V | Cross / Circle / Square / Triangle |
| Q / E / left Shift / right Shift | L1 / R1 / L2 / R2 |
| Enter / Tab | Start / Select |
| F9 | Request a development checkpoint |

## Older clones

**`prepare` fails with `recomp\original\SLES_503.58` not found.** Your clone predates the commit
`fix(pipeline): resolve the ELF path of the versioned templates in prepare`. Update it with `git pull`. To stay on the
old revision, copy the template to the root of the repository and name it explicitly:

```powershell
Copy-Item recomp/symtabfirst.toml dmc.local.toml
python scripts/pipeline.py prepare --elf original/SLES_503.58 --toml dmc.local.toml
```

Do not commit that copy.

**`bootstrap` rejects `vendor/PS2Recomp` after an update.** The list of patches has changed, and `bootstrap` never
replaces a patched tree on its own. If you have no changes of your own there, return to the pinned upstream commit and
run it again:

```powershell
git -C vendor/PS2Recomp status --short     # must print nothing
git -C vendor/PS2Recomp checkout --detach 14b1e5cb39b4af7e6fc12f9a29fdc751efde49d7
python scripts/pipeline.py bootstrap
```

Then repeat `tools`, `prepare`, `generate` and `build`. A patch can change the recompiler itself, and nothing warns you
if you generate with an old one.

## Release build

```powershell
cmake -S . -B C:/b/game -G "Visual Studio 17 2022" -A x64 `
      -DDMC_GENERATED_DIR=<generated-dir> -DDMC_MSVC_MP_JOBS=4 -DPS2X_ENABLE_FFMPEG=ON
cmake --build C:/b/game --config Release --target ps2EntryRunner --parallel 1 -- `
      /p:UseMultiToolTask=true /p:CL_MPCount=4
```

`<generated-dir>` is the absolute path, with forward slashes, of the folder that contains `register_functions.cpp`. It
is the `output` value in `recomp/config.toml`. The program is written under `C:/b/game/bin`. `pipeline.py run` only starts the program built by `pipeline.py build`, so start this one
yourself, from `original/` and with the variables of step 6:

```powershell
Set-Location original
& C:/b/game/bin/Release/dmc-recomp.exe SLES_503.58
```

**Use a multi-configuration generator** (Visual Studio or *Ninja Multi-Config*). With a single-configuration generator
and `CMAKE_BUILD_TYPE=Release`, PS2Recomp enables `/fp:fast /arch:AVX2 /GL`. The exact VU1 flag computation relies on
`/fp:precise`, and no result documented here was validated with those options.

The published [performance figures](PERFORMANCE.md) need a Release build, compiled VU1 programs and the 50 Hz option.

### FFmpeg

Movies are decoded with FFmpeg. The root `CMakeLists.txt` defaults `PS2X_ENABLE_FFMPEG` to `OFF`, so pass it
explicitly. With `ON`, CMake downloads a pinned prebuilt package. With `OFF` there is no download and movies have no
picture. `pipeline.py build` uses `ON`, and first checks that the package is present or can be downloaded;
`build --ffmpeg off` selects the other mode.

## Compiled VU1 programs (optional)

By default every VU1 program is interpreted. You can generate compiled versions from your own executable:

```powershell
python tools/vu1_replay/make_vu1c.py                # or add --fast-flags
```

This writes to `recomp/vu1c/`, which Git ignores. Re-run CMake and rebuild in Release, then select them at run time:

| `PS2X_VU1_NATIVE` | Behaviour |
|---|---|
| unset | Interpreter only |
| `interpreter` | Interpreter, with dispatcher statistics available |
| `native` | Compiled program when there is one, interpreter otherwise |
| `verify` | Interpreter decides; the compiled program runs on a copy and every difference is reported |

`--fast-flags` is off by default. See [vu1/VU1_RECOMPILATION.md](vu1/VU1_RECOMPILATION.md) and
[`tools/vu1_replay/README.md`](../tools/vu1_replay/README.md).

## Optional run-time settings

All are off by default. This table is not a full list of diagnostic switches.

| Setting | Effect | State |
|---|---|---|
| `PS2X_SCHED_VIDEO_PROFILE=auto` | 50 Hz fields once the game declares PAL. Without it the runtime keeps a 60 Hz schedule | Experimental |
| `PS2X_SCHED_VBLANK_HZ=50` | Forces the rate (24 to 120). Needed with older checkpoints, which do not store the video mode | Experimental |
| `PS2X_SCHED_MAX_HOST_LAG_MS=50` | Limits catch-up bursts after slow scenes | Experimental; tuned on one machine |
| `PS2X_IOP_HEAP_ALIAS=0x00020000:0x00080000` and `PS2X_SD_ADMA=1` | Movie sound. Both are required | Experimental |
| `DMC_GS_ASYNC=1` | Runs the software GS on its own thread | Experimental |
| `DMC_TSND_AUDIO=0` | Mutes the cutscene voice | Diagnostic |
| `PS2X_AUDIO_WAV=<file>` | Records the mixed audio | Diagnostic |
| `PS2X_VU1_STATS_SEC=<s>` | Prints VU1 statistics; `PS2X_VU1_NATIVE` must be set | Diagnostic |
| `PS2X_CHECKPOINT_SAVE_PATH=<file>` | Destination of F9 checkpoints; existing files are kept | Development |
| `DMC_DEVSTATE_LOAD=<file>` | Starts from a checkpoint | Development |

Checkpoints contain game memory. Never share them.

## Tests

```powershell
cmake -S vendor/PS2Recomp -B C:/b/tests -G "Visual Studio 17 2022" -A x64 `
      -DPS2X_BUILD_TEST=ON -DPS2X_BUILD_STUDIO=OFF -DPS2X_ENABLE_FFMPEG=ON `
      -DPS2X_ENABLE_RUNTIME_LOGS=OFF -DPS2X_ENABLE_SCCACHE=OFF
cmake --build C:/b/tests --config Release --target ps2x_tests --parallel 4
```

Run `ps2x_tests` with the two `PS2X_RUNTIME_ARENA_*` variables of step 6 and `PS2X_AUDIO_DEVICE=0`, but **without**
`PS2X_IOP_HEAP_ALIAS`, which changes addresses that some tests check. The recorded result with 45 patches,
built with Ninja, is 598 tests, 588 passed and 10 known failures. Two of them do not appear with Visual Studio, the
generator used above. That generator gave 572 tests, 564 passed and 8 known failures with 42 patches
([source](../analysis/notes/SCHED_PAL_VIDEO_PROFILE.md)); it has not been run with 45. Without the arena
variables more tests fail, for reasons unrelated to your change.
<!-- AFTER PATCH 47: replace with the result of the merged patch set. -->

Other checks:

- `DMC_CHECKPOINT_SELFTEST=1` runs the checkpoint self-tests.
- [`tools/gs_replay`](../tools/gs_replay/README.md) has a synthetic self-test that needs no game data. It links against
  the build tree of the tests above (`-DPS2X_PREBUILT_DIR=C:/b/tests`).
- The [`tools/vu1_replay`](../tools/vu1_replay/README.md) bench needs captures that are not distributed, and the
  instrumentation that recorded them has been retired. Use `PS2X_VU1_NATIVE=verify` instead.

## Downloads

| When | What |
|---|---|
| `bootstrap` | PS2Recomp and its wiki |
| `tools` | ELFIO, toml11, fmt, libdwarf, rabbitizer |
| `build` | raylib, nlohmann/json and, unless disabled, a prebuilt FFmpeg package |

Third-party libraries are pinned by tag, not by content hash. The PS2Recomp source is reproduced exactly; the resulting
programs are not guaranteed to be identical bit for bit.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| `prepare` cannot find `original\SLES_503.58` | The executable is missing or has another name |
| `prepare` cannot find `recomp\original\SLES_503.58` | [Older clone](#older-clones) |
| `prepare` says that the ELF does not match (*no coincide*) | The file in `original/` and the one passed to `--elf` are different |
| `generate` reports `Could not load ELF file` in its log | The path has accented letters or other non-ASCII characters |
| `bootstrap` rejects the vendor checkout | It has local changes, an older list of patches or is at another commit; see [Older clones](#older-clones) |
| `generate` rejects the output folder | It is not empty; run `prepare` again |
| CMake fails while cloning `toml11` | Path too long |
| `[RuntimeGuestArena:FATAL]` in the log | The two arena variables are missing |
| The game starts but reads no data | `PS2X_CD_IMAGE` is missing or wrong |
| Movies have no picture | Built without FFmpeg; also check the `DMC_P313_*` and `DMC_P314_*` variables |
| `run` ends with an error after a minute | That is the default time limit; pass `--seconds` |
