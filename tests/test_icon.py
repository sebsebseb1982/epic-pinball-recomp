from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]


class IconTests(unittest.TestCase):
    def test_ico_contains_the_expected_sizes(self) -> None:
        data = (ROOT / "src" / "platform" / "icon.ico").read_bytes()
        reserved, kind, count = struct.unpack_from("<HHH", data)
        self.assertEqual((reserved, kind), (0, 1))
        sizes = set()
        for index in range(count):
            width, height = struct.unpack_from("<BB", data, 6 + index * 16)
            sizes.add((width or 256, height or 256))
        self.assertEqual(sizes, {(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)})

    def test_png_is_not_empty(self) -> None:
        data = (ROOT / "src" / "platform" / "icon.png").read_bytes()
        self.assertTrue(data.startswith(b"\x89PNG\r\n\x1a\n"))
        self.assertEqual(struct.unpack(">II", data[16:24]), (256, 256))
        self.assertGreater(len(data), 1000)


if __name__ == "__main__":
    unittest.main()
