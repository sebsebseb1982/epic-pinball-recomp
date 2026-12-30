# Release contract

## Policy

Releases are calculated from Conventional Commits on `master`. Before 1.0,
`feat` and breaking changes increment the minor version; `fix`, `perf` and
`revert` increment the patch version. Other types publish nothing. Changing
breaking changes to a major increment is a deliberate 1.0 policy change.

A real remote `v0.0.0` tag is required before semantic-release can calculate
later versions. Do not create or push tags/releases unless the maintainer has
asked for that publication. Without any version tag semantic-release would
start at `1.0.0`: `release.yml` therefore stops with a warning. It cannot create
the tag itself, because `GITHUB_TOKEN` may not push a tag on a commit whose
workflow files differ from those of `master`. The maintainer does it once, on the
first commit:

```sh
git tag v0.0.0 a67b9ec
git push origin v0.0.0
```

From then on, a push containing a release-producing commit can
publish both a tag and player-visible artifacts; announce it first.

## Artifact names

The following names are a shared contract between CMake, CI, packaging,
documentation, tests and the updater (`src/update/self_update.h`):

```text
epic-pinball-X.Y.Z-windows-x64.zip
epic-pinball-X.Y.Z-linux-x64.tar.gz
epic-pinball-X.Y.Z-portmaster-aarch64.zip
SHA256SUMS
```

Each archive has one top-level `epic-pinball-X.Y.Z-<platform>/` directory (or
the documented PortMaster layout), the executable(s), licenses and only the
`data/PUT_GAME_DATA_HERE.txt` placeholder. No original or derived commercial
file is included. `SHA256SUMS` covers every published archive.

The PortMaster working filename is `epic-pinball-wip.zip`; CI renames the
artifact to the versioned name only after building and testing it. The package
contains `build-info.json` and binary hashes so stale or foreign binaries are
refused.

## Build and test lanes

- Windows x64: Visual Studio 2022, static pinned SDL2, CTest and ZIP.
- Linux x64: GCC/Ninja, system SDL2, CTest and tar.gz.
- Linux x64 with AddressSanitizer and UBSan (`EPIC_SANITIZE=ON`), without SDL:
  the core and its synthetic tests. libopenmpt itself is not instrumented.
- PortMaster AArch64: pinned Zig target `aarch64-linux-gnu.2.28`, SDL 2.0.12
  headers and a link-only stub, ELF inspection, launcher syntax check, and a
  package built twice and compared. The stub and original data never enter the package.

CI has no commercial data. Real-data tests must skip cleanly there and run
locally before release when a legal copy is available. A cross-compile is not
a hardware validation.

## PortMaster eligibility and WIP status

The local package is explicitly experimental (`exp:true`, `rtr:false`) until
a real console trial is recorded with device, firmware and source commit. An
official PortMaster submission additionally requires the current crew's
eligibility review, especially for reconstruction method and provenance. Do
not represent a local WIP ZIP as accepted by PortMaster.

## Updates

The program updates itself from the published files (`src/update/`, dialogs in
`src/platform/updates.*`). It asks before its first network access and again before
installing, supports `--offline`, checks the SHA-256 of the archive and the paths
inside it, stages the new files in `.update/`, keeps the replaced ones until the
next start and rolls back on failure. `data/` and `conf/` are never touched.

So keep the names and layouts above, the names of the executables and `SHA256SUMS`.
The PortMaster launcher is outside the replaced directory: a new version must still
run with an older launcher. A build whose `EPIC_VERSION` is not a version number
(`dev` by default, `dev-<commit>` in CI) never looks for updates.

Checksums detect accidental corruption; they are not a
signature against a compromised release account.
