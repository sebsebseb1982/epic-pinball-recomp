---
name: development-practices
description: Repository practices for every change: work directly on master, keep small green mainline commits, protect commercial data, and build/test before commit or push. Use before modifying files or performing any git operation.
---

# Development practices

## Work in mainline

Make changes directly on `master`. Do not create a feature branch or open a
pull request for the maintainer's own work. This chooses where to work, not
when to publish: commit or push only when asked or already authorized.

Before changing anything:

1. Check the branch and working tree.
2. If another branch or uncommitted foreign work is present, stop and ask;
   never stash, move, merge or discard it silently.
3. Fetch and fast-forward/update `master` without creating a merge commit when
   a remote exists and the user has authorized network/git operations.

Each mainline commit must build and pass tests. Split large features into
small steps and keep unfinished behavior unreachable until its final step.

## Before committing

- Run the build and every test available locally, including real-data tests
  when a legal copy is present. Report anything not run.
- Never commit original game files, saves, extracted assets, imported
  libraries, REA/Ghidra output or derived commercial data.
- Commit only this change's files, not unrelated working-tree modifications.
- Follow `CONTRIBUTING.md` and Conventional Commits.

## Before pushing

- A push containing `feat`, `fix`, `perf`, `revert` or a breaking change may
  publish a release. Announce that consequence first.
- The pre-push hook must be enabled with `git config core.hooksPath .githooks`.
  Do not bypass it except in a documented emergency.
- If the remote moved, rebase local commits, rerun tests, then push. Never
  force-push `master`.
- Repair a broken mainline before starting unrelated work.

Exceptions: an explicit user request for a branch/PR, an external contributor
working from a fork, or branch protection. An exception applies to one change.
