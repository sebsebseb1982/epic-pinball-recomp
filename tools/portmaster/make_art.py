#!/usr/bin/env python3
"""Build the PortMaster cover from two captures of the port (needs Pillow).

port/screenshot.png: a table being played, 640x480, as the console shows it.
art/title.png:       the main menu, 640x480.
port/cover.png:      400x300 on a transparent background, the format of PortMaster
                     covers (muOS box art): the table with the menu's logo in front.

The pictures in them belong to the owners of the game (see THIRD_PARTY_NOTICES.md).
To replace the captures, with your own copy of the game in data/:

  epic-pinball --data data --table 1 --game --demo --headless --window --frames 1488 --snapshot table.bmp
  epic-menu-real-data-tests data --dump DIR      (writes DIR/main.bmp)
  python tools/portmaster/make_art.py --table table.bmp --menu DIR/main.bmp

Without argument, only the cover is built again. package.py only copies the PNG files.
"""

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).resolve().parent
PORT = HERE / "port"
ART = HERE / "art"
SCREEN = (640, 480)
SIZE = (400, 300)
SCENE = (0, 0, 616, 440)  # part of the screenshot that is shown: left, top, right, bottom
LOGO = (0, 30, 640, 180)  # the same for the menu


def import_capture(source: Path, destination: Path) -> None:
    """Enlarge a capture to 640x480 without smoothing it, as the port does."""
    with Image.open(source) as capture:
        capture.convert("RGB").resize(SCREEN, Image.Resampling.NEAREST).quantize(256).save(destination, optimize=True)


def build_cover(screenshot: Image.Image, title: Image.Image) -> Image.Image:
    cover = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    scene = screenshot.convert("RGB").crop(SCENE)
    scene = scene.resize((round(scene.width * 266 / scene.height), 266), Image.Resampling.LANCZOS)
    cover.paste(scene, (SIZE[0] - scene.width, 0))

    # The logo, framed, with a drop shadow, at the bottom left.
    front = title.convert("RGB").crop(LOGO)
    front = front.resize((280, round(front.height * 280 / front.width)), Image.Resampling.LANCZOS)
    framed = Image.new("RGB", (front.width + 4, front.height + 4), (90, 70, 60))
    framed.paste(front, (2, 2))
    x, y = 6, SIZE[1] - framed.height - 6
    shadow = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rectangle(
        (x + 4, y + 4, x + framed.width + 3, y + framed.height + 3), fill=(0, 0, 0, 170)
    )
    cover = Image.alpha_composite(cover, shadow.filter(ImageFilter.GaussianBlur(3)))
    cover.paste(framed, (x, y))
    return cover


def build() -> None:
    with Image.open(HERE / "port" / "screenshot.png") as screenshot, Image.open(ART / "title.png") as title:
        build_cover(screenshot, title).save(PORT / "cover.png", optimize=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--table", type=Path, help="Capture of a table, replaces port/screenshot.png")
    parser.add_argument("--menu", type=Path, help="Capture of the main menu, replaces art/title.png")
    args = parser.parse_args()
    if args.table:
        import_capture(args.table, PORT / "screenshot.png")
    if args.menu:
        import_capture(args.menu, ART / "title.png")
    build()


if __name__ == "__main__":
    main()
