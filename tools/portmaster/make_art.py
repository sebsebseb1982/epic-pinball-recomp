#!/usr/bin/env python3
"""Draw original, deterministic WIP artwork; no original game pixels are used.

The current PNGs are explicit placeholders, not screenshots of gameplay. Replace
screenshot.png with a real 640x480 capture once the SDL renderer is playable,
then run this script again to rebuild the 400x300 PortMaster cover.
"""

from __future__ import annotations

from pathlib import Path
import random

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
PORT = HERE / "port"


def font(size: int) -> ImageFont.ImageFont:
    return ImageFont.load_default(size=size)


def centered(draw: ImageDraw.ImageDraw, xy: tuple[int, int], text: str, face: ImageFont.ImageFont, fill: str) -> None:
    draw.text(xy, text, font=face, fill=fill, anchor="mm")


def playfield() -> Image.Image:
    image = Image.new("RGB", (640, 480), (5, 12, 28))
    draw = ImageDraw.Draw(image)
    rng = random.Random(1993)
    for y in range(480):
        draw.line((0, y, 640, y), fill=(5, 12 + y * 18 // 480, 28 + y * 35 // 480))
    for _ in range(90):
        x, y = rng.randrange(640), rng.randrange(480)
        draw.point((x, y), fill=(70, 110, 160))

    draw.rounded_rectangle((94, 24, 546, 456), radius=28, fill=(12, 35, 58), outline=(80, 190, 210), width=4)
    draw.polygon([(130, 70), (510, 70), (480, 350), (160, 350)], fill=(18, 55, 76), outline=(50, 130, 150))
    for x in (150, 190, 450, 490):
        draw.line((x, 92, x + (-25 if x < 320 else 25), 330), fill=(50, 120, 140), width=3)
    for x, y, colour in ((245, 145, (240, 80, 110)), (395, 145, (240, 180, 60)), (320, 225, (80, 210, 170))):
        draw.ellipse((x - 34, y - 34, x + 34, y + 34), fill=colour, outline=(230, 240, 255), width=3)
        draw.ellipse((x - 15, y - 15, x + 15, y + 15), fill=(15, 35, 55))
    for x, y in ((200, 260), (440, 260), (270, 305), (370, 305)):
        draw.ellipse((x - 13, y - 13, x + 13, y + 13), fill=(220, 230, 240))
    draw.line((320, 82, 320, 270), fill=(70, 130, 150), width=2)
    draw.arc((205, 245, 330, 390), 15, 145, fill=(230, 240, 250), width=12)
    draw.arc((310, 245, 435, 390), 35, 165, fill=(230, 240, 250), width=12)
    draw.ellipse((315, 92, 333, 110), fill=(245, 250, 255), outline=(130, 170, 200), width=2)
    draw.ellipse((319, 95, 325, 101), fill=(255, 255, 255))
    draw.rectangle((110, 408, 530, 448), fill=(3, 10, 20), outline=(50, 100, 130), width=2)
    centered(draw, (320, 428), "1UP   000000       BALL 1", font(20), (90, 230, 210))
    return image


def build() -> None:
    scene = playfield()
    draw = ImageDraw.Draw(scene)
    draw.rectangle((0, 0, 640, 58), fill=(3, 8, 20))
    centered(draw, (320, 28), "EPIC PINBALL - ENGINE WIP", font(28), (110, 230, 220))
    draw.rectangle((0, 458, 640, 480), fill=(3, 8, 20))
    centered(draw, (320, 469), "ORIGINAL ARTWORK - NOT GAMEPLAY", font(13), (160, 180, 200))
    scene.save(PORT / "screenshot.png", optimize=True)

    cover = scene.resize((400, 300), Image.Resampling.LANCZOS).convert("RGBA")
    shade = Image.new("RGBA", cover.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    sd.rectangle((0, 0, 400, 82), fill=(2, 7, 18, 225))
    sd.rectangle((0, 244, 400, 300), fill=(2, 7, 18, 225))
    cover = Image.alpha_composite(cover, shade)
    cd = ImageDraw.Draw(cover)
    centered(cd, (200, 27), "EPIC", font(18), (110, 230, 220))
    centered(cd, (200, 53), "PINBALL", font(32), (245, 245, 250))
    centered(cd, (200, 264), "NATIVE RECONSTRUCTION", font(15), (110, 230, 220))
    centered(cd, (200, 284), "WORK IN PROGRESS", font(12), (180, 190, 210))
    cover.save(PORT / "cover.png", optimize=True)


if __name__ == "__main__":
    build()
