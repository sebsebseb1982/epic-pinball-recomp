#!/usr/bin/env python3
"""Generate the project's original pinball icon (no original game artwork)."""

from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "platform"


def make_icon() -> Image.Image:
    image = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((8, 8, 248, 248), radius=52, fill=(5, 18, 38, 255), outline=(70, 210, 215, 255), width=8)
    draw.arc((38, 112, 132, 224), 5, 150, fill=(225, 240, 245, 255), width=17)
    draw.arc((124, 112, 218, 224), 30, 175, fill=(225, 240, 245, 255), width=17)
    for box, colour in (( (48, 42, 100, 94), (240, 80, 110, 255)), ((156, 42, 208, 94), (240, 180, 60, 255))):
        draw.ellipse(box, fill=colour, outline=(240, 245, 250, 255), width=4)
    draw.ellipse((92, 82, 164, 154), fill=(190, 215, 230, 255), outline=(245, 250, 255, 255), width=4)
    draw.ellipse((103, 91, 145, 133), fill=(245, 250, 255, 255))
    draw.ellipse((111, 96, 127, 112), fill=(255, 255, 255, 255))
    draw.arc((99, 99, 157, 151), 20, 130, fill=(110, 150, 180, 255), width=4)
    return image


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    icon = make_icon()
    icon.save(OUT / "icon.png", optimize=True)
    icon.save(
        OUT / "icon.ico",
        format="ICO",
        sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)],
    )
    (OUT / "icon.rc").write_text(
        '#include <windows.h>\nIDI_ICON1 ICON "icon.ico"\n', encoding="ascii", newline="\n"
    )


if __name__ == "__main__":
    main()
