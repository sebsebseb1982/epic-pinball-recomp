# Audit of the reference repository

## Scope

Before implementing this port, all history of
`sebsebseb1982/3d-ultra-minigolf-recomp` was reviewed read-only at commit
`c639e0eadbe362241afe928732225e1c8369758f`.

- **52 commits** are reachable from HEAD: 41 non-merge commits and 11 merges.
- Every commit was examined in reverse topological order with its message,
  stats and relevant diff. Both parents and the resulting tree of every merge
  were compared.
- Tags run from `v0.0.0` to `v0.10.0`; the final skills commit is after the
  last tag.
- This was a history audit, not a test run. Test counts quoted by that project
  are historical claims, not results reproduced here.

The shorter default `git log` listing can omit commits brought in by merges;
it must not be used to claim that the whole history was reviewed.

## Complete commit sequence

| # | Commit | What the audit retained |
| ---: | --- | --- |
| 1 | `02e636d` | Initial technical foundation, static readers, tests, cross-builds and WIP PortMaster smoke package; explicitly not playable. |
| 2 | `daaeacf` | LZO/RLE/BMX/depth/palette decoders in Python and C++, compared on real archives. |
| 3 | `ecff403` | Scene reader and SDL viewer; a viewer is explicitly not the game. |
| 4 | `e63e979` | Build and package every deliverable; automated releases. |
| 5 | `8bcad76` | Windows short temporary paths in tests. |
| 6 | `ca15bcf` | Recover register arguments in Ghidra exports. |
| 7 | `2488521` | Headless scripts, geometry, collisions, physics and match simulation. |
| 8 | `daca5d9` | In-game rendering, leaderboard, sound decoding and music. |
| 9 | `e00c932` | Full application loop, menus, films, input scripts, settings and scores. |
| 10 | `c39c227` | Visual fidelity fixes checked against original footage. |
| 11 | `d07e62d` | Menu bar, About box and credits. |
| 12 | `80360e0` | SDL 2.0.12 compatibility and consistent ARM rounding. |
| 13 | `849bfa9` | PortMaster launches the real game after checking user data. |
| 14 | `f75e96a` | Player documentation and known differences. |
| 15 | `d92e823` | Record the practice-mode check. |
| 16 | `e075325` | Merge M1: integrates commits 2–15; tree equals second parent. |
| 17 | `57af55e` | Require a real remote `v0.0.0` tag for releases. |
| 18 | `e060d2d` | Merge M2: release-tag fix; tag `v0.1.0`. |
| 19 | `01ffa39` | Contribution guide, issue forms, commitlint, stale bot and pre-push hook. |
| 20 | `4d9293f` | Reset only the displayed score list, with regression test. |
| 21 | `45014fa` | Add the French 1.0 edition and centralize edition differences. |
| 22 | `15cd307` | Merge M3: score fix and French edition; tag `v0.2.0`. |
| 23 | `d9c3ff2` | Translations, release reader and transactional self-update. |
| 24 | `fd7e95f` | Four computer-player levels using simulation rehearsal. |
| 25 | `c1d189b` | Original/enhanced choice, consent-based HTTP, restart and port menus. |
| 26 | `8e9615e` | Web Site opens the port repository. |
| 27 | `848d853` | Record enhancement validation. |
| 28 | `f4941b1` | Merge M4: updates, computer players and enhanced mode; tag `v0.3.0`. |
| 29 | `a6e99e5` | Optional smooth club rotation; original rounding remains available. |
| 30 | `921de6a` | Enhanced preferences drawn as an in-game sign. |
| 31 | `877e956` | Human/computer selector drawn as a sign. |
| 32 | `5cbb033` | Stop sounds when unloading a course. |
| 33 | `661a4f1` | Merge M5: presentation and audio fixes; tag `v0.4.0`. |
| 34 | `99fd275` | Update announcement and dialogs in the game's visual language. |
| 35 | `6ba329d` | First-run questions in that style; tag `v0.5.0`. |
| 36 | `9cb8b32` | New deterministic TCP/UDP network protocol and socket tests; tag `v0.6.0`. |
| 37 | `c164e82` | CD audio through CUE/BIN, with MIDI fallback. |
| 38 | `5ec5b89` | Correct the windmill's stereo ADPCM stream. |
| 39 | `01f494b` | Merge M6: join CD-audio and ADPCM branches; tag `v0.7.0`. |
| 40 | `0c6fae7` | Correct update-sign position and occlusion. |
| 41 | `a0ecd96` | Merge M7: sign fix; tag `v0.7.1`. |
| 42 | `cdb514e` | Preserve one resting position after a moving object. |
| 43 | `5d99e38` | Enhanced-only release for a ball stuck in Jungle. |
| 44 | `433b491` | Merge M8: stuck-ball fixes; tag `v0.7.2`. |
| 45 | `a05d290` | Remove WIP/trial marking after a reported muOS trial; `rtr:false` remains. |
| 46 | `da53490` | Merge M9: PortMaster-tested branch. |
| 47 | `9f90b83` | Original generated icon and Windows resources. |
| 48 | `3817bb1` | Merge M10: icon branch; tag `v0.8.0`. |
| 49 | `5cf76c9` | PortMaster Wi-Fi update while preserving data, conf and launcher. |
| 50 | `cba8618` | Merge M11: console update; tag `v0.9.0`. |
| 51 | `8d8e5b5` | Real cover and screenshot in the package/catalog; tag `v0.10.0`. |
| 52 | `c639e0e` | Agent skills for debugging and mainline development. |

### Merge verification

M1–M5 and M7–M11 have a tree identical to their second parent. M6
(`01f494b`) is the exception: it combines two diverged branches and its tree
differs from both parents. Omitting merge analysis would therefore miss real
work, especially the union of CD audio and the stereo fix.

## Conventions to apply here

1. **Freeze inputs first.** Record exact editions and hashes; read originals
   statically and never execute them or their patches.
2. **Use vertical slices.** Evidence → format documentation → bounded decoder
   → synthetic tests → headless verifier → C++ caller → comparison → written
   limitations. Compilation alone is not completion.
3. **Keep layers dependent in one direction:** `core` → `engine` → `game` →
   `ui` → `platform`; SDL is confined to the platform boundary. Network and
   updates must not invert that dependency.
4. **Test without commercial data.** Synthetic malformed/truncated/hostile
   fixtures are mandatory. Real-data tests skip cleanly when files are absent.
5. **Separate simulation from presentation.** Headless deterministic traces
   precede SDL rendering, audio and manual play.
6. **Package early but honestly.** A reproducible WIP package is useful before
   the game works; `exp:true` is removed only after a recorded hardware trial.
7. **Keep additions optional.** Enhanced behavior is centralized and can be
   disabled to recover original behavior.
8. **Treat release naming as an API.** CMake, CI, updater, documentation and
   tests share archive suffixes, checksums and directory layout.
9. **Update transactionally and only with consent.** Preserve `data/` and
   `conf/`, verify downloads, stage replacements and support rollback. A
   checksum from the same server detects corruption, not a malicious release.
10. **Use original artwork with clear rights.** Do not copy reference icons or
    commercial captures. Any later gameplay screenshot exception must be
    explicit in notices. That exception now exists: the PortMaster cover and
    screenshot are captures of the port, listed in `THIRD_PARTY_NOTICES.md`.
11. **Document what was not validated.** Linux play, gamepads, listening,
    other firmwares, network between machines and Wi-Fi updates are not proven
    by a successful cross-compile.

## Reference limitations not copied blindly

- Its README lists SHA-256 for supported editions, but the audited runtime
  `--check-data` primarily identifies names and sizes. This port will not
  claim hash authentication unless its own implementation really verifies the
  complete digest.
- Commercial screenshots were added late as a documented exception, while
  some older texts still say “no game files”. Texts and notices must agree.
- Documented CTest/Python counts became stale as the project evolved. This
  port records actual local commands and results instead of copying counts.
- Its history uses branches/PRs, while the final development skill prescribes
  direct mainline commits. This repository chooses **direct `master` with
  small green commits**, and aligns its guide and skills with that choice.
- No splash pipeline exists in the reference HEAD. One would be a new design,
  not a recovered convention.
- Personal funding links, game maps, menus, formats, addresses, hashes and
  artwork are not generic templates and are not copied.

## Resulting repository contract

The Epic Pinball repository keeps the useful structure: C++20/SDL2, layered
sources, pinned analysis tools, synthetic and optional real-data tests,
Windows/Linux/AArch64 builds, exact PortMaster allowlist, reproducible ZIPs,
an original icon, English player documentation and French technical notes.
It does not inherit the reference's game-specific code or its unverified
claims.
