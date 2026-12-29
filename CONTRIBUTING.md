# Contributing

Thanks for your interest in Epic Pinball — RECOMP. Bug reports, fixes,
documentation and tests on real hardware are welcome.

## Before you start

- Open an issue first for substantial changes.
- Never commit original commercial files: no `PINBALL.EXE`, `EPn.EXE`, DAT,
  PIN, PSM, TFP, MUS, ZIP, save file, extracted asset, imported library or
  Ghidra/REA pseudocode. `data/` contains only its placeholder in Git.
- Do not attach those files to issues or pull requests. Name the edition and
  provide hashes only when needed.
- Behavior and presentation changes must cite the original evidence. An odd
  original behavior is not automatically a bug.
- Contributions are accepted under GNU GPL v3 or later, as in `LICENSE`.

The maintainer works directly on `master` with small green commits. External
contributors without write access use a focused fork and pull request.

## Reporting a bug

Use the issue forms and include:

- port version (`epic-pinball --version`) and supported data edition;
- OS, CPU architecture and, for PortMaster, device/firmware;
- exact reproduction steps, table, rules and input sequence;
- relevant log and a screenshot or short video when useful;
- what you expected and what actually happened.

Never upload the original data or derived assets. Check the documented known
limits first.

## Building and testing

Requirements: CMake 3.21+, a C++20 compiler (Visual Studio 2022 or GCC 11+),
and Python 3.12 for the Python tests.

```sh
python -m pip install -r tools/requirements-analysis.txt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests -p "test_*.py" -v
```

On Windows, configure with `-G "Visual Studio 17 2022" -A x64`.
Synthetic tests need no game data. Tests using real files run only when
`EPIC_PINBALL_DATA` or the local ignored `data/` directory is available; run
them before committing when you have a legal copy.

Enable the pre-push hook once per clone:

```sh
git config core.hooksPath .githooks
```

It builds `build/` in Release and runs CTest, including real-data tests when
present. Set `EPIC_HOOK_BUILD_DIR` for another build directory. `--no-verify`
is for emergencies only.

## Commits and releases

Use [Conventional Commits](https://www.conventionalcommits.org):

```text
<type>(<optional scope>): <short description>
```

| Type | Release effect before 1.0 |
| --- | --- |
| `feat` | minor |
| `fix`, `perf`, `revert` | patch |
| `docs`, `refactor`, `test`, `build`, `ci`, `chore`, `style` | none |
| breaking change | minor (major only after the 1.0 policy change) |

Commit only files belonging to the change. Build and run all available tests
first. A push containing `feat`, `fix`, `perf`, `revert` or a breaking change
may publish a release and must be announced before pushing. Never force-push
`master` or bypass the hook.

See `docs/RELEASING.md` and `docs/REFERENCE.md` for the release contract and
the reference-history audit.
