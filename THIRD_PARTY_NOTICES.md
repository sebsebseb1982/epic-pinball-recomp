# Third-party notices

New project code and documentation are distributed under GNU GPL v3 or later;
see `LICENSE`. Third-party material retains its own license and copyright.

## SDL2

SDL2 is used for the window, input, rendering and audio. SDL2 is distributed
under the zlib license; the license text is in `licenses/SDL2.txt`. Desktop
builds use the pinned version selected in `CMakeLists.txt`. For PortMaster, the
firmware provides SDL2 and the link-only stub is never distributed.

## libopenmpt and audio components

Offline and real-time PSM playback use **libopenmpt 0.8.11**, statically linked
from the pinned makefile source archive:

- URL: <https://lib.openmpt.org/files/libopenmpt/src/libopenmpt-0.8.11+release.makefile.tar.gz>
- SHA-256: `ae4066f3b1d2d1dd7989d6cefd94a01a3b4c4ef486a534e4bdb3a70eaad755ca`
- upstream tag `libopenmpt-0.8.11`, commit
  `d11e2f5b83686aba96e8d100fa25463ba819e5f7`.

The baseline contains 149 translation units, including reverb and plugins.
`NO_REVERB` and `NO_PLUGINS` are **not** defined; in particular, the latter is
broken in pristine 0.8.11. zlib, mpg123, ogg/vorbis, miniz, minimp3, stb_vorbis,
PortAudio, PulseAudio, SDL, FLAC and sndfile backends are not compiled. Their
notices are not required for code absent from the binary. FetchContent downloads
and extracts the archive only in an ignored build directory; no libopenmpt source
archive, object file or binary library is vendored in the repository or package.

The runtime distributions include `LIBOPENMPT-LICENSE.txt` (BSD-3-Clause),
`MPT-BSD-3-CLAUSE.txt`, `MPT-BSL-1.0.txt`, `TINYFFT-LICENSE.txt` (TinyFFT,
BSD-2-Clause), `DIGIBOOSTER-ECHO-LICENSE.txt` (BSD-2-Clause), and
`LIBOPENMPT-ATTRIBUTIONS.md`. The attributions cover the compiled MO3/UNMO3
decompression code (Johannes Schultz/OpenMPT Devs and Laurent Clévy, BSD terms
with permission), OPL (Schism Tracker contributors, relicensed to BSD with
permission), Opal (Shayde/Reality, public domain, with modifications by JP
Cimalando), TinyFFT (Ryuhei Mori), DigiBooster Echo (Grzegorz Kraszewski), and
the other public-domain origins identified in that file. Upstream source headers
and credits remain applicable; no additional license is invented here.

PortMaster also includes the existing runtime notices for Zig 0.16.0,
libc++, libc++abi, libunwind and compiler-rt (`ZIG-LICENSE.txt`,
`LIBCXX-LICENSE.txt`, `LIBCXXABI-LICENSE.txt`, `LIBUNWIND-LICENSE.txt` and
`RUNTIME-NOTICE.txt`). Desktop packages include the audio notices above and
SDL2; they do not bundle the PortMaster Zig runtime. These notices do not grant
any rights to the user's commercial Epic Pinball modules or other game data.

## Epic Pinball HD — format and engine reference

The DOS MZ, PCX, playfield, palette, sprite, collision, physics and sound-bank
work is reconstructed from static analysis and from the GPL-3.0-or-later
reference project <https://github.com/tmm22/epic-pinball-hd>, commit
`6fbb254d9627c7c8a5ab21d39e8539577693762e` (accessed December 28, 2026).
Relevant reference material includes `tools/{epexe,extract,pcx,sprites,collision,sfx}.py`,
`app/Sources/PinballCore/ClassicEngine.swift`,
`app/Sources/PinballRender/TableExe.swift` and `docs/formats/`.
Adapted code is marked in its file headers and remains under GPL v3 or later.
`scenarios/ep2-serve-layer1-plunge.json` is adapted from that project's
`tools/emu/scenarios/EP2/hand/serve_layer1_plunge.json` and contains only
synthetic initial state and inputs, not executable code or extracted assets.
`scenarios/ep7-flat-wall.json` is a two-frame synthetic truncation of the
reference project's pre-existing original-checked `flat_wall_hit` invariant.
It contains only synthetic initial state and inputs, not an original trace,
executable code or extracted assets, and is not a new original-execution golden.
No original game executable, decompilation, extracted asset or imported library
from that project is included here.

## Reference reconstruction projects

The pinned REA runner (`tools/epic_pinball/rea.py`, `tools/rea.py` and
`tests/test_rea.py`) is adapted from
<https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp>, commit
`c639e0eadbe362241afe928732225e1c8369758f`, under GNU GPL v3 or later.

The PortMaster build/package tooling is adapted from
<https://github.com/sebsebseb1982/jill-of-the-jungle-recomp>, commit
`58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb`, itself based on the 3D Ultra
Minigolf project above. This includes `inspect_elf.py`, `zig-aarch64.cmake`,
the download/stub/toolchain structure, build-information checks, reproducible
ZIP writing, the exact package allowlist and their tests. Epic Pinball target
names, metadata and launcher are specific to this project. The source
and history of both reference projects remain available at their URLs; these
adaptations are provided under the same GPL v3 or later terms.

`ZIG-LICENSE.txt`, `LIBCXX-LICENSE.txt`, `LIBCXXABI-LICENSE.txt`,
`LIBUNWIND-LICENSE.txt` and `RUNTIME-NOTICE.txt` come from the pinned Zig
0.16.0 distribution and the reference projects. See
`licenses/RUNTIME-NOTICE.txt` for their exact origin.

## Reused update code

`src/update/` and its tests are adapted from *The Incredible Machine — RECOMP*
(<https://github.com/sebsebseb1982/the-incredible-machine-recomp>), which took them
from the 3D Ultra Minigolf project above and from *Crusader: No Remorse — DECOMP*
(<https://github.com/sebsebseb1982/crusader-no-remorse-decomp>), all under GNU GPL
v3 or later. `tools/portmaster/make_art.py` comes from the first of them too. On
Linux the libcurl of the system is loaded when the player agrees to look for
updates; it is neither linked nor distributed.

## REA, Ghidra, Node.js and JDK

REA 7.1.0 (<https://github.com/morluto/rea>, MIT) is pinned by the analysis
runner and downloaded by npm when explicitly requested. It is a development
tool, not linked to the game and not included in release packages. Ghidra
12.2, Node.js 24.22.1 and Temurin JDK 25 are separate local prerequisites;
their installations and analysis output are not redistributed here.

Capstone, NumPy, Pillow and Unicorn may be used by local analysis and
differential tests. They are not required by the native game and are not
bundled in its packages. Their respective licenses remain with their authors.

## Original data and artwork

No original *Epic Pinball* executable, music, sound, table, font, image or
extracted data is redistributed by this project, apart from what is seen in the
captures listed below. You must supply your own
legally obtained copy. *Epic Pinball* and its content remain the property of
their respective rights holders; this unofficial project is not affiliated
with or endorsed by Epic Games, Digital Extremes, Epic MegaGames or GOG.

`tools/portmaster/port/screenshot.png` and `tools/portmaster/art/title.png` are
captures of the port running with the original data, and
`tools/portmaster/port/cover.png` is built from them by
`tools/portmaster/make_art.py`. The pictures in them belong to those rights
holders and are not covered by the license of this project. They only serve to
recognise the game in a list of ports. `src/platform/icon.png` and `icon.ico` are original
artwork generated by `tools/make_icon.py`.
