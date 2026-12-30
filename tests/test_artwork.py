from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "portmaster"))

import make_art  # noqa: E402
import make_icon  # noqa: E402


class ArtworkTests(unittest.TestCase):
    """The committed pictures are those that the tools draw.

    Pixels are compared, never the files: Pillow compresses with zlib-ng, whose output
    depends on the processor.
    """

    def assert_same_picture(self, built: Path, committed: Path, tolerance: int = 0) -> None:
        with Image.open(built) as first, Image.open(committed) as second:
            self.assertEqual(first.size, second.size, committed.name)
            self.assertEqual(first.info.get("sizes"), second.info.get("sizes"), committed.name)
            for size in sorted(first.info.get("sizes", {first.size})):
                if "sizes" in first.info:
                    first.size = second.size = size
                difference = ImageChops.difference(first.convert("RGBA"), second.convert("RGBA"))
                worst = max(high for _, high in difference.getextrema())
                self.assertLessEqual(worst, tolerance, f"{committed.name} {size}")

    def test_portmaster_cover_is_reproducible(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            with mock.patch.object(make_art, "PORT", output):
                make_art.build()
            # The blur and the reduction use floating point: allow a rounding difference.
            self.assert_same_picture(
                output / "cover.png", ROOT / "tools" / "portmaster" / "port" / "cover.png", tolerance=2
            )

    def test_icon_is_reproducible(self) -> None:
        platform = ROOT / "src" / "platform"
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            with mock.patch.object(make_icon, "OUT", output):
                make_icon.main()
            self.assert_same_picture(output / "icon.png", platform / "icon.png")
            self.assert_same_picture(output / "icon.ico", platform / "icon.ico", tolerance=2)
            self.assertEqual(
                (output / "icon.rc").read_text(encoding="ascii"),
                (platform / "icon.rc").read_text(encoding="ascii"),
            )


if __name__ == "__main__":
    unittest.main()
