# Contributing

Thank you for your interest. This is an experimental reverse-engineering project, so careful observations and reviews
are as useful as code.

## Before you start

- Read the [README](README.md) for the current state and [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) for known defects.
- Search the [research guide](docs/RESEARCH.md): the question may already have been studied, or an idea refuted.
- For anything larger than a small fix, [open an issue](https://github.com/Gui-Tora/dmc-recomp/issues) first.

English is preferred for issues, pull requests and `docs/`. Spanish is fine too; most research notes are in Spanish.

## Never submit game material

Do not attach or commit, in any form:

- the executable, disc image, BIOS or extracted assets;
- generated C++ or programs built from it;
- checkpoints (`.dmck`), memory dumps or GS captures.

Short references needed to explain a finding, such as an address, a symbol name or a few instructions, are fine.
Do not submit code copied from leaked source or from projects whose license is incompatible with GPL-3.0-only.

Check logs before posting them. They can contain your user name and local paths.

## Ways to help

| Area | Example |
|---|---|
| Clean-clone builds | Follow [docs/BUILDING.md](docs/BUILDING.md) on another machine and report where it fails |
| Comparison with the original | Describe a difference with the same scene in PCSX2 or on a console |
| Review | Try to refute a conclusion in a research note |
| GS and VU accuracy | See the open items in [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) |
| Sound driver | Music and sound effects are not implemented |
| Documentation | Corrections, and English summaries of Spanish notes |

## Reporting a problem

Include:

1. the commit, and whether the build is Debug or Release;
2. the SHA-256 of your executable (not the file);
3. the `PS2X_*` and `DMC_*` variables you set;
4. how you reached the scene: cold boot or checkpoint;
5. what you expected, what happened, and whether you compared it with PCSX2;
6. the relevant lines of the log.

## Pull requests

1. Work on a branch and target `master`. Keep one topic per pull request.
2. Put the change where it belongs: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md#where-a-change-belongs). Changes to
   PS2Recomp are submitted as patches, never as a modified `vendor/`.
3. Follow [AGENTS.md](AGENTS.md). Its rules apply with or without AI tools.
4. Say what you verified and what you did not. Compare failing tests by name with the unmodified build.
5. Add a line to `CHANGELOG.md` and update the affected page in `docs/`.

Use a type prefix and describe the change, for example
`fix(gs): apply half-open triangle coverage rule (patch 35)`.

AI-assisted contributions are welcome if you have checked them. An assistant's explanation is not evidence.

If a fix is also valid for PS2Recomp in general, consider proposing it
[upstream](https://github.com/ran-j/PS2Recomp).

## License

The project is licensed under GPL-3.0-only ([LICENSE](LICENSE)). By contributing you agree that your contribution is
distributed under that license.
