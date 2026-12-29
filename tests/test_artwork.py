from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "portmaster"))

import make_art  # noqa: E402
import make_icon  # noqa: E402


class ArtworkTests(unittest.TestCase):
    def test_portmaster_artwork_is_reproducible(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            with mock.patch.object(make_art, "PORT", output):
                make_art.build()
            for name in ("cover.png", "screenshot.png"):
                self.assertEqual(
                    (output / name).read_bytes(),
                    (ROOT / "tools" / "portmaster" / "port" / name).read_bytes(),
                    name,
                )

    def test_icon_is_reproducible(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            with mock.patch.object(make_icon, "OUT", output):
                make_icon.main()
            for name in ("icon.png", "icon.ico", "icon.rc"):
                self.assertEqual(
                    (output / name).read_bytes(),
                    (ROOT / "src" / "platform" / name).read_bytes(),
                    name,
                )


if __name__ == "__main__":
    unittest.main()
