import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ScenarioTests(unittest.TestCase):
    def test_versioned_scenarios_are_bounded(self) -> None:
        paths = sorted((ROOT / "scenarios").glob("*.json"))
        self.assertGreaterEqual(len(paths), 3)
        for path in paths:
            with self.subTest(path=path.name):
                scenario = json.loads(path.read_text(encoding="utf-8"))
                self.assertIn(scenario["table"], (1, 2, 7, 13))
                self.assertGreater(scenario["frames"], 0)
                self.assertLessEqual(len(scenario["inputs"]), scenario["frames"])
                self.assertEqual(scenario.get("mode", "physics"), "physics")
                self.assertIn("ball", scenario)

    def test_ep7_flat_wall_is_headless_bounded(self) -> None:
        scenario = json.loads((ROOT / "scenarios" / "ep7-flat-wall.json").read_text(encoding="utf-8"))
        self.assertEqual(scenario["table"], 7)
        self.assertEqual(scenario["frames"], 2)
        self.assertEqual(scenario["inputs"], [])
        self.assertEqual(scenario["on_drain"], "stop")
        self.assertFalse(scenario["serve_on_empty"])
        self.assertEqual(scenario["mode"], "physics")
        self.assertEqual(scenario["ball"]["active"], 1)
        self.assertEqual(scenario["ball"]["layer"], 0)
        self.assertEqual(scenario["ball"]["x"], 90)
        self.assertEqual(scenario["ball"]["y"], 76)
        self.assertEqual(scenario["ball"]["vx"], -300)
        self.assertEqual(scenario["ball"]["vy"], 0)
        self.assertNotIn("balls", scenario)
        self.assertNotIn("params", scenario)
        self.assertNotIn("pokes", scenario)
        self.assertIn("not a new original-execution golden", scenario["description"])

    def test_ep13_parity_has_exact_input_count(self) -> None:
        scenario = json.loads((ROOT / "scenarios" / "ep13-limited-parity.json").read_text(encoding="utf-8"))
        self.assertEqual(scenario["frames"], 46)
        self.assertEqual(len(scenario["inputs"]), 46)
        self.assertEqual(scenario["inputs"].count(4), 43)
        self.assertEqual(scenario["inputs"].count(0), 3)


if __name__ == "__main__":
    unittest.main()
