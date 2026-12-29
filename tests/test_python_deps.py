from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import check_python_deps as deps  # noqa: E402


class PythonDependencyTests(unittest.TestCase):
    def requirements(self, text: str) -> Path:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        path = Path(temporary.name) / "requirements.txt"
        path.write_text(text, encoding="utf-8")
        return path

    def test_exact_versions_pass(self) -> None:
        path = self.requirements("capstone==5.0.9\nPillow==13.0.0\n")
        with mock.patch.object(deps.metadata, "version", side_effect=lambda name: {"capstone": "5.0.9", "Pillow": "13.0.0"}[name]):
            self.assertEqual(deps.check(path), [])

    def test_missing_mismatched_and_malformed_are_reported(self) -> None:
        path = self.requirements("capstone==5.0.9\nmissing==1.0\nbad requirement\n")
        def version(name: str) -> str:
            if name == "capstone":
                return "5.0.7"
            raise deps.metadata.PackageNotFoundError(name)
        with mock.patch.object(deps.metadata, "version", side_effect=version):
            errors = deps.check(path)
        self.assertEqual(len(errors), 3)
        self.assertTrue(any("installed 5.0.7" in error for error in errors))
        self.assertTrue(any("missing" in error for error in errors))
        self.assertTrue(any("expected name==version" in error for error in errors))


if __name__ == "__main__":
    unittest.main()
