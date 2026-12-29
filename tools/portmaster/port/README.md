# Epic Pinball for PortMaster — experimental

This package is an AArch64 build of the native C++20/SDL2 reconstruction. It
contains **no Epic Pinball executable, artwork, music, sound or table data**.
The cover and screenshot are original artwork made for this port.

## Install

1. Install `epic-pinball-wip.zip` with PortMaster.
2. Copy your own files from the supported DOS edition into
   `ports/epic-pinball/data/`. See `PUT_GAME_DATA_HERE.txt` in that directory.
3. Start **Epic Pinball (experimental)**. The script runs `epic-data` first;
   if a file is missing or its SHA-256 is unknown, read `log.txt` and stop.
   The game then opens on the original menu, drawn from your own files.

The original programs are read as data and are never run by the port. The
`data` directory is not modified. High scores and options are kept in
`ports/epic-pinball/conf` as `hiscore.pin` and `config.pin`, copied from your own
files the first time.

## Controls

| | Menu | Table |
| --- | --- | --- |
| D-pad | Select | Look around while the ball waits |
| A | Enter | Plunger |
| B | Back | |
| L, R | Previous, next help page | Flippers |
| X, Y | | Nudge |
| Start | Enter | Quit: A for yes, B for no |
| Back | Back | Pause |

For the initials of a high score, Up and Down choose a letter, A goes to the next one, B rubs
out and Start ends.

## Status

This is a work in progress, not a completed or hardware-validated port. The
package is reproducible and its ELF dependencies are checked (AArch64, observed
glibc 2.27 maximum for `epic-pinball` and 2.17 for `epic-data`, system SDL2).
Menu, options and high-score paths are covered by automatic tests with dummy
drivers, but no full console trial, physical-controller session or listening test
has been reported. The package remains explicitly marked experimental.

## Build

From the source repository, with the pinned Python requirements installed:

```sh
python tools/portmaster/build.py --version 0.1.0
python tools/portmaster/package.py --allow-wip
python tests/test_portmaster.py
```

`build.py` uses Zig 0.16.0, SDL 2.0.12 headers and the pinned libopenmpt 0.8.11
source fetched into the ignored build tree. The link-only SDL stub and all
libopenmpt source/object files stay out of the ZIP; the firmware provides SDL2
at runtime and libopenmpt is linked statically. The ZIP's exact allowlist
includes the SDL2, libopenmpt, TinyFFT, DigiBooster, MO3/OPL/Opal attribution and
Zig/libc++/libunwind runtime notices.

The native targets are cross-built and their ELF files inspected. Synthetic
dummy-driver callbacks exercise SFX and PSM mixing/transport, but this is not a
listening test, original-audio fidelity claim, hard-real-time guarantee or
physical-console validation. No QEMU or physical-console trial has been
performed; a fresh build is required after source changes.
