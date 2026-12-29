# Audio reconstruction plan

## Current state

SFX, offline PSM playback and real-time device integration are implemented and
validated with dummy callbacks. AArch64 packaging and licenses are reproduced
and verified. This document records the implementation and external-library
proof; it is not a claim of original audio fidelity or glitch-free playback.

## SFX mixer

`SFXn.PIN` supplies signed 8-bit mono samples. Table N uses bank N; the
original launcher menus used bank 0. The custom M5a launcher is currently
silent and opens no audio device. The mixer shall preserve:

- four logical voices allocated round-robin in the order 1, 2, 3, 0, with the
  oldest voice replaced by a fifth concurrent effect;
- the launcher trim `(paragraphs + 1) * 16`, `length - 0x28` and signed samples;
- live rate changes and 16.16 steps `floor(rate * 65536 / output_rate)`;
- nearest-neighbour output in classic mode, with optional linear interpolation;
- pan from `ah >> 4` or `ball_x / 20`, clamped to 15 and mapped to stereo;
- original sweeps as retriggered sample trains, not automatic pitch glides (EP1:
  `src/game/ep1_sound.*`, with the original one-sound queue and live rate);
- sample-accurate offline rendering for tests, plus a separate real-time queue.

The pan law and master/music balance remain estimates until compared with
original output. No PC-speaker fallback is planned in the first audio slice.
M5a persists master/music/SFX percentages and applies them to child game modes.
Its nearest/linear option changes the SDL scale-quality hint and SFX mixer; it
does **not** reconfigure libopenmpt's internal PSM interpolation.

## PSM music

Table N uses `SONGN.PSM`; the original launcher menus used SONG0, while the
custom M5a launcher is silent. Modules have one subsong, four channels except
SONG0/SONG13 with eight. The backend is **libopenmpt 0.8.11**, called through
its C API:

- `openmpt_module_create_from_memory2` on the control thread;
- `openmpt_module_set_repeat_count(module, -1)` for the original loop;
- `openmpt_module_set_render_param` for interpolation;
- `openmpt_module_read_float_stereo` into preallocated buffers;
- `openmpt_module_destroy` only after rendering has stopped;
- `openmpt_free_string` for returned strings.

Module creation, parameter changes and destruction must not race the audio
callback. Control changes go through a queue; individual module objects are not
thread-safe. Hard-real-time behavior and render cost still need measurement on
the target device.

## Proven external build research

The pinned Makefile archive is:

- URL: `https://lib.openmpt.org/files/libopenmpt/src/libopenmpt-0.8.11+release.makefile.tar.gz`
- SHA-256: `ae4066f3b1d2d1dd7989d6cefd94a01a3b4c4ef486a534e4bdb3a70eaad755ca`
- upstream tag: `libopenmpt-0.8.11`, commit
  `d11e2f5b83686aba96e8d100fa25463ba819e5f7`.

A minimal external-dependency configuration was built in a temporary research
workspace with `STATIC_LIB=1`, `SHARED_LIB=0`, `DYNLINK=0`, examples/tests off,
and zlib/mpg123/ogg/vorbis/miniz/minimp3/stb_vorbis/portaudio/pulse/SDL/FLAC/
sndfile disabled. It contains 149 translation units; upstream has no literal
PSM-only build switch.

Proof obtained:

- Windows x64 static archive: 149/149 AMD64 COFF members;
- AArch64 static archive: 149/149 `EM_AARCH64` members;
- synthetic new-PSM and PSM16 playback and infinite repeat passed on Windows;
- AArch64 smoke executables linked and passed ELF inspection, with maximum
  observed glibc requirement 2.27 (target ceiling 2.28).

**Not proven:** MSVC compatibility, execution on AArch64, commercial Epic
modules, bit-exact fidelity, hard-real-time behavior or performance. The
Windows proof used Zig/MinGW-UCRT, so the desktop integration must rebuild the
library with MSVC rather than assuming ABI compatibility. Baseline is preferred
over `NO_REVERB` until actual module effects are reviewed. `NO_PLUGINS` fails in
pristine 0.8.11 and must not be used without a maintained patch and full tests.

## Notices required at integration

Include the applicable libopenmpt BSD-3-Clause text, `src/mpt` BSD-3-Clause and
BSL-1.0 texts, TinyFFT BSD-2-Clause, DigiBooster Echo BSD-2-Clause, MO3/OPL and
public-domain attributions, and the runtime notices already used for Zig and
libc++/libunwind/compiler-rt. Disabled codec libraries do not need notices for
code that was not compiled. Final distribution requires a separate license
review; this plan does not grant rights to Epic Pinball or its modules.

## Validation status and remaining work

Completed offline: all 14 real banks render nonzero signed PCM at several rates;
all 14 real PSM files open with expected channel/subsong counts, render nonzero
audio, loop and pause/resume correctly; round-robin replacement, pan, sweep
timing, WAV headers and deterministic offline renders; MSVC desktop and Zig
AArch64 builds and ELF inspection.

Remaining for hardware validation: actual playback on a real output device and
console performance measurement. Dummy callbacks now cover music start,
pause/resume without rewinding, stop/start and invalid-driver mute behavior.
No claim of glitch-free console audio or original MASI fidelity is made.
