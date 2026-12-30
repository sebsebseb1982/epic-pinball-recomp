# Epic Pinball for PortMaster — experimental

This package is an AArch64 build of the native C++20/SDL2 reconstruction. It
contains **no Epic Pinball executable, music, sound or table data**, and no
artwork apart from what is seen in the two captures of its cover and screenshot.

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
| X, Y | Y: updates (main menu) | Nudge |
| Start | Enter | Quit: A for yes, B for no |
| Back | Back | Pause |
| M + Start, or Back + Start | Leave the game | Leave the game |

For the initials of a high score, Up and Down choose a letter, A goes to the next one, B rubs
out and Start ends.

## Updates

If you agree, the game looks for a new version on GitHub when it starts, and can
install it over Wi-Fi. This needs the libcurl of the system. `data/` and `conf/` are
never touched, and the launcher `Epic Pinball.sh` is not updated. If the search
fails, `log.txt` says why. To change your answer, press Y in the main menu or delete
`conf/updates.cfg`. Updating has not been tried on a console yet.

## Reporting a problem

Send `ports/epic-pinball/log.txt`. It holds the version, the checks of the data
files, the display, controller and sound found by SDL, and the time taken by the
pictures of the menu and of each table.

## Artwork

`cover.png` and `screenshot.png` are made of captures of this port running with the
original files; the pictures in them belong to the owners of the game. PortMaster
copies them to the catalogue of muOS, which shows them in the list of ports.
`tools/portmaster/make_art.py` builds the cover from the captures.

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
