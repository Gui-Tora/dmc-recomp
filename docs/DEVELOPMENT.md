# Development guide

How work is done in this repository. The binding rules are in [AGENTS.md](../AGENTS.md); this page explains the usual
workflow. To contribute for the first time, start with [CONTRIBUTING.md](../CONTRIBUTING.md).

## Where a change belongs

| Change | Place | Do not |
|---|---|---|
| Behaviour of PS2Recomp or its runtime | New patch in `patches/`, listed in `upstream.lock.json` | Commit a modified `vendor/` |
| Behaviour specific to this game | `runtime/`, tied to the executable's identity | Put it in a general patch if it can be avoided |
| Translation configuration | `recomp/symtabfirst.toml` | Edit generated C++ |
| Compiled VU1 programs | `tools/vu1_replay/` | Commit anything from `recomp/vu1c/` |
| Findings | `analysis/notes/`, plus a row in the [index](../analysis/notes/RESEARCH_INDEX.md) | Rely on a private file without saying so |
| Current status for readers | `README.md` and `docs/` | Copy it into several places |

## Investigating a defect

1. **Reproduce it** and record the commit, build type, scene and variables.
2. **Find the first difference** between the original game in PCSX2 and the recompiled build. A late symptom is rarely
   the cause.
3. **Decide what evidence would settle the question** before collecting it, and check for precedents in later
   PS2Recomp commits, PCSX2 and ps2sdk. Precedents are leads, not proof.
4. **Test the hypothesis** with the smallest experiment that could refute it.
5. **Fix the cause**, add a test that fails without the fix, and compare the result from a cold boot.
6. **Have significant conclusions reviewed** by someone who did not implement the fix, include the corrections and
   validate again.
7. **Write it down**, including what turned out to be wrong, and preserve the result before starting work that builds on it.
   Commits can be grouped by milestone.

A defect is not closed because a change appears to work. It is closed when the cause is shown and the result validated.

Label conclusions FACT, INFERENCE or HYPOTHESIS; use NOT DEMONSTRATED for claims that lack evidence. Notes in Spanish
use HECHO, INFERENCIA, HIPÓTESIS and NO DEMOSTRADO.

## Working on a patch

1. Run `python scripts/pipeline.py bootstrap` to get a clean patched tree.
2. Make the change in `vendor/PS2Recomp` and test it.
3. Export it as a patch with LF line endings, following the conventions in
   [`patches/README.md`](../patches/README.md).
4. Add the file and its SHA-256 to `upstream.lock.json`, and update `patched_commit`.
5. Bootstrap a clean clone and confirm that it reproduces `patched_commit`.
6. Document the reason, evidence, tests and limits in `patches/README.md`.

Patches already in the lock file are pinned byte for byte. Correct them with a new patch, not by editing the old one.

Before touching a header, check whether the generated code includes it: that would recompile about 10,000 files.

## Tests by area

| Area | Check |
|---|---|
| Any runtime or recompiler change | `ps2x_tests`; compare failures **by name** with the unmodified build |
| Software GS | `gs_replay selftest`, plus replay of your own captures |
| VU1 generator or dispatcher | `PS2X_VU1_NATIVE=verify` with `PS2X_VU1_VERIFY_STRICT=1` over the affected scenes |
| Checkpoint format | `DMC_CHECKPOINT_SELFTEST=1`, then save and load in a new process |
| Audio | Deterministic WAV output (`PS2X_AUDIO_WAV`) compared with a reference |
| Visible behaviour | Cold boot, compared with PCSX2 |

Commands are in [BUILDING.md](BUILDING.md#tests).

## Measuring performance

Compare only runs with the same scene, starting state, settings and machine. Alternate the variants, repeat them, record
other load on the system and report every run, including discarded ones. State the commit, build type, scene and unit.
[PERFORMANCE.md](PERFORMANCE.md) shows the format.

## Files that must stay local

Executables, disc images, BIOS files, extracted assets, generated code, compiled programs, checkpoints, memory dumps
and GS captures. Captures and checkpoints contain game memory even when their names do not suggest it.

Git already ignores these folders:

| Folder | Contents |
|---|---|
| `original/` (except its README) | Your executable and `SYSTEM.CNF` |
| `recomp/generated/`, `recomp/vu1c/` | Generated code |
| `vendor/`, `build/`, `logs/` | Checkouts, builds and logs |
| `mc0/`, `mc1/` | Memory cards |
| `analysis/local/` | Local builds, captures and working files |

Notes must not contain personal names, e-mail addresses or absolute local paths. If a result depends on data that
cannot be published, include the relevant numbers in the note and mark the source as *not published*.

## Documents

| Document | Purpose | Update it when |
|---|---|---|
| [README](../README.md) | Status and entry point | The visible state changes |
| [KNOWN_ISSUES](KNOWN_ISSUES.md) | Open defects and limits | One is found, narrowed or fixed |
| [PERFORMANCE](PERFORMANCE.md) | Current figures | A new baseline is accepted |
| [ROADMAP](ROADMAP.md) | Direction | A decision is made |
| [CHANGELOG](../CHANGELOG.md) | What changed | A change reaches `master` |
| `analysis/notes/` | Evidence at a point in time | During the investigation; later corrections are added, not rewritten |

## Use of AI tools

Much of the implementation and analysis is done with AI assistants. Implementing a change and trying to refute it are
kept as separate roles, so that no one signs off their own work. AI output is not evidence: that comes from the
original code, observed behaviour, PCSX2, and reproducible tests.
