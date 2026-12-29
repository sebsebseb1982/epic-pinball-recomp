# Reconstruction method

## Scope and provenance

This is a native C++20/SDL2 reconstruction, not a wrapper around DOSBox and
not a distributable static translation of the original x86 program. The
original DOS executables are read as data and are never run by the game or by
the project's analysis scripts.

Two independent technical references are used:

- REA/Ghidra observations on the user's own supported files;
- the GPL-3.0-or-later format/engine documentation of `tmm22/epic-pinball-hd`
  and the repository conventions of the author's Jill of the Jungle and 3D
  Ultra Minigolf reconstructions.

`sp00nznet/epicpinball` was reviewed as an additional technical reference. Its
static C lift and DOS/VGA/MASI compatibility layer are **not copied into this
project**: a prebuilt translated binary would contain derived original code
and is not the distribution model used here.

## Actual REA run on the supported EP1

Local provider diagnosis passed with REA 7.1.0, Node 24.22.1, Ghidra 12.2 and
Temurin JDK 25.0.5.1. REA identified EP1.EXE as `dos-mz`, architecture `x86`,
with SHA-256
`74386323e39a039e2864db852a178a7f0829a33490ced83420179f331837365f`.

| Query | Result | Evidence ID |
| --- | --- | --- |
| `inspect` | 8 segments, 56 procedures, 133 strings | `ev_8fb3232dcbb66e978b5ad157fde63dd9bf0f5b001438bc488f48499604a40041` |
| `search entry --kind procedures` | entry at linear `0x42230` | `ev_183d7988074b4afce01223a1e56153e61f7c2b89280af7d753cd337eacccace3` |
| `instructions 0x43954` | physics-step body and 16-bit instructions | `ev_d6a3959989612017db178a455ada823a6ac6c6b762869b4cf46d74c85afd0e01` |
| `decompile 0x43954` | pseudocode used only as a cross-check | `ev_c8d4f48faaf60323f5277c11b2d10a16c43832b0a48254cd9180a67017736a50` |

`0x43954` is original EP1 `cs:1724` plus Ghidra's linear load base. The
instruction listing confirms, among other things, the five-slot loop, the
1/128-pixel accumulators, EP1's cap of 5, the ±2000 clamp, the `y=3` upward
reset and the `0x180` collision limit. Pseudocode alone is not treated as
proof; the instruction listing and independent extractors agree with it.

Reproduce the queries with `tools/analysis/inspect_table.py`; see
`tools/analysis/README.md`. Complete JSON and pseudocode remain in gitignored
local analysis directories and are not release inputs.

## Work cycle for each module

1. Choose a small boundary: MZ relocation parsing, one PCX, the ball template,
   one integration step, one collision response — not "the whole engine".
2. Record the executable SHA-256 and distinguish file offsets, segment:offset
   addresses and REA linear addresses.
3. Read instructions, pseudocode, xrefs and callers. Recover data structures
   and side effects before naming a function.
4. Write maintainable C++ with bounded reads and explicit 16-bit wrapping and
   signed-division semantics. Do not paste `FUN_...` decompiler output into
   the build.
5. Add synthetic tests that need no commercial data. When the user's files
   are available, compare behavior with locally generated oracle data; skip
   those tests cleanly elsewhere.
6. Document fallbacks and unknowns. A decoder or a physics routine is not
   "the game works" until its real callers, rendering, rules and input use it.

## Validation assets are local only

The analysis workspace can produce `collision.json`, `sprites.json`,
`engine.json` and `rules.json` for all thirteen supported tables. These files
are useful differential oracles, but they are derived from commercial data.
They stay outside the repository and release ZIPs. Tests use synthetic
fixtures by default and opt into the real files with `EPIC_PINBALL_DATA` or a
local `data/` directory.

For all thirteen supplied tables, the local analysis found the playfield,
palette, collision ranges, sprites and physics parameter blocks. EP8 retains
explicit launch/serve/nudge overrides; it must not silently inherit EP1's
plunger behavior. Rule extraction also reports unsupported operations on some
tables, so rule coverage is reported per table rather than claimed globally.

## Determinism and portability

Classic physics uses integer arithmetic only. Emulate 16-bit wrapping,
unsigned comparisons and truncation-toward-zero division explicitly; do not
let C++ signed overflow or host `long` width choose the behavior. Disable
floating-point contraction for any enhanced mode. PortMaster and desktop
builds must produce the same trace for the same input and initial state.

The native code has no x86 host dependency. AArch64 is a cross-build target,
not proof of correctness: ELF/glibc/SDL dependencies, traces and real console
behavior still require separate validation.
