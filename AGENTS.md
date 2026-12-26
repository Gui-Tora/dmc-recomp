# Working rules for dmc-recomp

These rules apply to everyone who works on this repository, with or without AI tools.
The project is an experimental static recompilation of *Devil May Cry* (PS2, PAL) built on PS2Recomp.

- Current status, setup and build steps: [README.md](README.md).
- Patch format and how patches are applied: [patches/README.md](patches/README.md).
- Pinned upstream: `upstream.lock.json`. Notes on that upstream revision: [analysis/UPSTREAM.md](analysis/UPSTREAM.md).
- Earlier investigations, including refuted ideas: [analysis/notes/RESEARCH_INDEX.md](analysis/notes/RESEARCH_INDEX.md).

Read the first three before changing code, and search the index before opening a new line of work.

## 1. Claims and evidence

1. Label conclusions in permanent notes:
   - **FACT**: observed directly, or shown by primary evidence.
   - **INFERENCE**: follows reasonably from facts.
   - **HYPOTHESIS**: possible, not yet shown.
2. Never present a hypothesis as a fact. Do not claim a milestone, or that the whole game is viable, without evidence
   from a run.
3. Do not invent addresses, regions, function names, SIDs or ELF identities.
4. Prefer primary evidence: ELF bytes, `.symtab`, disassembly (Rabbitizer), guest memory, reproducible logs, the
   original game running in PCSX2, and exact binary comparisons.
5. Generated C++ and runtime logs show what the recompiled build does. They do not show what the original game does,
   because the translator can be wrong.
6. Use Ghidra for navigation and cross-references. Where its function boundaries disagree with `.symtab` or the ELF,
   the ELF wins.
7. Copy hashes and measurements from tool output, not by hand. Say which commit, build and scene each figure belongs to.

## 2. Finding causes

1. Compare a correct run with the recompiled one and look for the **first** observable difference. Do not chase later
   symptoms as the root cause.
2. State the result concretely: "PCSX2 and the recompiled build match up to X. They first differ at Y: PCSX2 does A,
   the recompiled build does B."
3. Do not implement a fix before locating that difference, unless the maintainer asks for it.
4. When comparing with PCSX2, use the same ELF and game revision, equivalent PCs where possible, and binary dumps
   rather than manual transcription. Record arguments, memory and state, and keep observation apart from interpretation.
   PINE is suitable for memory reads; use a debugger for breakpoints, registers and stepping.
5. PCSX2 is a valuable reference for the behaviour of the original game. When it conflicts with verified measurements of
   PS2 hardware, prefer the hardware evidence and document the discrepancy. Matching PCSX2 does not replace the analysis of
   why the recompiled build differs.
6. Before adding behaviour to PS2Recomp or the runtime, check for a later upstream fix, an equivalent case in another
   PS2Recomp project, and documented behaviour in PCSX2 or ps2sdk. These are leads, not proof: show that a solution
   applies to this ELF and this code path before using it.

## 3. Reproducible experiments

1. Record what is needed to repeat a run: commit, patch set, executable hash, command, starting state and every
   relevant environment variable. Set those variables in the launcher and clear inherited `DMC_*` and `PS2X_*` values.
2. Before trusting a result, confirm in the log that the options under test were active. If a test fails unexpectedly,
   run the unmodified reference with the same harness before calling it a regression.
3. Decide whether a run finished from its exit code and result files, not from a message about the wrapper that
   launched it.
4. Compare performance only between runs with the same scene, starting state and settings on the same machine. Record
   system load, and discard and repeat contaminated runs.
5. A fix that changes game behaviour can change the workload. Take a new baseline after it.
6. A `.dmck` checkpoint keeps state produced by the build that saved it. Validate fixes from a cold boot, or from a
   checkpoint created with the fix.

## 4. Diagnostics and stand-ins

1. Keep temporary instrumentation small, limited to the current problem, documented and easy to remove. Keep test hooks
   out of normal builds.
2. Do not patch values, jump targets, pointers, buffers or return values just to make execution advance, except as an
   explicit diagnostic experiment.
3. Every fictitious return value or behaviour needs a note with the reason and evidence, the hypothesis it tests, the
   observed effect and the condition for removing it.
4. Do not turn a diagnostic into a permanent fix without evidence. Preserve the evidence it produced before removing it.

## 5. Protecting results

1. Give each investigation, and each run within it, its own new output directory. Scripts must refuse to write to a
   directory that already holds results.
2. When you copy a script from an earlier phase, pass the output root explicitly and check every path it writes to
   before the first run.
3. Never overwrite historical evidence. Treat the results of closed investigations as read-only, and do not rebuild over
   an executable that a note or manifest cites. Put a correction or a new run beside the old one.
4. Do not delete, clean, prune or rewrite evidence or Git history without the maintainer's approval, an exact list of
   paths, and a verified copy of anything that cannot be rebuilt. A backup that is pending or unverified does not count.
   Check first that no active build depends on it.
5. If something is overwritten or lost, record what happened, what was affected and what was recreated. Never present a
   recreated file as the original.

## 6. Code, patches and builds

1. Keep these separate:

   | Content | Location |
   |---|---|
   | Generated C++ (never edited by hand, never committed) | `recomp/generated/` and its local mirrors |
   | Devil May Cry specific code | `runtime/` |
   | General PS2Recomp changes | documented patches in `patches/` |

2. Tie every game-specific binding or patch to the ELF's SHA-256, name, entry point and CRC32.
3. Keep `vendor/PS2Recomp` clean and at the `patched_commit` in `upstream.lock.json`. Change the upstream `commit` only
   as an explicit decision.
4. A general patch must be justified, documented and comparable with the upstream baseline. Keep game-specific changes
   out of it where reasonably possible.
5. Before closing a phase with a modified vendor tree, review the changes, preserve the useful ones as patches and
   revert the rest.
6. Patches and the identity of the patched commit are pinned byte for byte. Keep LF line endings, and check that a
   clean clone reproduces `patched_commit`.
7. Prefer the smallest incremental build. Regenerate, clean or rebuild everything only when unavoidable, and record why.
   Do not do it just to synchronise an executable if static analysis or incremental instrumentation is enough.
8. Before changing a header shared with the generated code, check whether it would recompile thousands of files. Prefer
   the runtime, unshared `.cpp` files or specific hooks.

## 7. Closing work

1. A session may cover several related investigations. Give each one its own identifier, output directory and conclusion.
2. Close and preserve each investigation locally and separately, before starting another that builds on its results:
   1. Validate the results and label them (section 1).
   2. Write its note, and a SHA-256 manifest for new evidence.
   3. Record the closure, what remains open and what still has no commit or external backup.
3. Commits and external backups may be grouped by milestone or session:
   1. Review `git diff` and make the commits that the maintainer has approved (section 8).
   2. Back up the evidence that Git does not hold, and verify the copy. A finished transfer is not a verified backup.
   3. Until that copy is verified, treat the local evidence as the only one.
4. Before starting a new phase, run `git status` and check that earlier closed results are preserved, and that any pending
   commit or backup is recorded.
5. If a hypothesis is refuted, keep it. Record what it was, what supported it, what refuted it and the current status.
6. Do the same for mistakes in method: a wrong Ghidra architecture, a misread opcode, faulty instrumentation. Notes are
   a chain of evidence, not a story in which the answer was always known.

## 8. Git

1. Commits in the maintainer's working copy need the maintainer's approval. It can be given for one commit, or in advance
   for a bounded set within a phase. Approval for a set must state the branch, the content covered and where it ends, such
   as a number of commits or a milestone. Anything outside those limits needs a new approval. Contributors are free to
   commit and push in their own forks and open pull requests for review.
2. Every push, pull request, merge, tag, release or message made on the maintainer's behalf needs its own explicit
   approval. So does rewriting history. Approval to commit covers none of these, and a backup authorises nothing in Git.
3. Work on a branch and reach `master` through a pull request.
4. Each commit is one reproducible milestone, not a small edit to a note: notes can be edited freely during a phase.
   Keep temporary files, large logs, builds, modified vendor trees and unreviewed experiments out of it.
5. Use a type prefix and describe the finding or change, for example
   `docs: locate blocker 002 divergence at unhandled IOP RPC` or
   `fix(gs): apply half-open triangle coverage rule (patch 35)`.
6. Read-only Git commands can still write or use the network. For audits, set `GIT_OPTIONAL_LOCKS=0`,
   `GIT_NO_LAZY_FETCH=1` and `GIT_TERMINAL_PROMPT=0`.

## 9. Temporary files

1. Check free space and set a size limit before a test that writes large data. Run one large test at a time.
2. When it ends, keep the results and remove only the temporary data that the test created.
3. Do not close processes or delete files that you did not create.

## 10. Privacy and game data

1. Never commit the ELF, disc image, BIOS, assets, generated code, executables built from it, checkpoints or memory dumps.
2. Keep personal names, email addresses, absolute local paths, account details and credentials out of files, logs and
   commit messages. Check the diff before each commit.
3. `analysis/local/` is private and ignored by Git. A public note must include the evidence it relies on, or say that
   the source is not public.
