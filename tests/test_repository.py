from pathlib import Path, PurePosixPath
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
FORBIDDEN_SUFFIXES = {".exe", ".dat", ".pin", ".psm", ".tfp", ".mus", ".npy", ".gpr", ".rep"}
ORIGINAL_NAME = re.compile(r"^(?:PINBALL|EP\d+|ID\d+|SFX\d+|SONG\d+|MDRV\d+|HISCORE|CONFIG)\.(?:EXE|DAT|PIN|PSM|TFP|MUS|ZIP|PIF|INI|DOC)$", re.IGNORECASE)
PERSISTENCE_NAME = re.compile(
    r"^(?:(?:settings|highscores)\.json(?:\.bad.*|\.lock|\.tmp-\d+)?|updates\.cfg)$", re.IGNORECASE
)


def candidate_files() -> list[PurePosixPath]:
    result = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard"],
        cwd=ROOT,
        check=True,
        capture_output=True,
        text=True,
    )
    return [PurePosixPath(line) for line in result.stdout.splitlines() if line]


class RepositoryTests(unittest.TestCase):
    def test_no_original_or_derived_commercial_files_are_candidates(self) -> None:
        violations = []
        for path in candidate_files():
            suffix = path.suffix.lower()
            root = path.parts[0] if path.parts else ""
            if root in {"original", "extracted", "analysis", "scratch", "research_notes", "reports", "saves"}:
                violations.append(f"derived-data directory: {path}")
            if suffix in FORBIDDEN_SUFFIXES or suffix == ".zip":
                violations.append(f"commercial/binary suffix: {path}")
            if ORIGINAL_NAME.match(path.name):
                violations.append(f"original file name: {path}")
            if PERSISTENCE_NAME.match(path.name):
                violations.append(f"persistence state: {path}")
        self.assertEqual(violations, [])

    def test_data_contains_only_its_placeholder(self) -> None:
        files = [path for path in candidate_files() if path.parts and path.parts[0] == "data"]
        self.assertEqual(files, [PurePosixPath("data/PUT_GAME_DATA_HERE.txt")])

    def test_persistence_state_is_ignored(self) -> None:
        paths = [
            "conf/settings.json",
            "settings.json",
            "highscores.json",
            "updates.cfg",
            "settings.json.lock",
            "highscores.json.lock",
            "saves/settings.json.bad.1",
            "settings.json.tmp-42",
        ]
        for path in paths:
            with self.subTest(path=path):
                ignored = subprocess.run(
                    ["git", "check-ignore", "-q", "--", path], cwd=ROOT, check=False
                )
                self.assertEqual(ignored.returncode, 0, f"not ignored: {path}")


if __name__ == "__main__":
    unittest.main()
