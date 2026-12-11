# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Tests for tools/port/parity_map.py: every legacy UI wiring has an entry in app/parity-map.json, and entries are
well formed (ported needs an element and a test; dropped needs an ADR)."""
import json
import pathlib
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "port"))

import parity_map as pm  # noqa: E402

INVENTORY = """# UI inventory

## FormA (2 handlers)

| Handler | Control.Event | Caption |
|---|---|---|
| `OkButton_Click` | OkButton.Click | OK |
| `FormA_Shown` | (called directly) |  |

## FormB (1 handlers)

| Handler | Control.Event | Caption |
|---|---|---|
| `Unit_Click` | UnitC.Click | C |
| `Unit_Click` | UnitF.Click | F |
"""


class ParityMapTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.inv = pathlib.Path(self.tmp.name) / "inv.md"
        self.inv.write_text(INVENTORY, encoding="utf-8")

    def tearDown(self):
        self.tmp.cleanup()

    def keys(self):
        return pm.inventory_keys(self.inv)

    def test_every_inventory_row_has_an_entry(self):
        self.assertEqual(self.keys(), ["FormA::OkButton_Click@OkButton.Click", "FormA::FormA_Shown@direct",
                                       "FormB::Unit_Click@UnitC.Click", "FormB::Unit_Click@UnitF.Click"])
        mapping = pm.initial_map(self.keys())
        self.assertEqual(pm.problems(mapping, self.keys()), [])
        del mapping["FormB::Unit_Click@UnitF.Click"]
        self.assertIn("missing: FormB::Unit_Click@UnitF.Click", pm.problems(mapping, self.keys()))

    def test_unknown_key_fails(self):
        mapping = pm.initial_map(self.keys())
        mapping["FormC::Nope@X.Click"] = {"status": "pending"}
        self.assertIn("unknown: FormC::Nope@X.Click", pm.problems(mapping, self.keys()))

    def test_invalid_status_fails(self):
        mapping = pm.initial_map(self.keys())
        mapping["FormA::OkButton_Click@OkButton.Click"] = {"status": "done"}
        self.assertTrue(any("status" in p for p in pm.problems(mapping, self.keys())))

    def test_ported_needs_element_and_test(self):
        mapping = pm.initial_map(self.keys())
        mapping["FormA::OkButton_Click@OkButton.Click"] = {"status": "ported", "element": "ok"}
        self.assertTrue(any("test" in p for p in pm.problems(mapping, self.keys())))
        mapping["FormA::OkButton_Click@OkButton.Click"] = {"status": "ported", "test": "okWorks"}
        self.assertTrue(any("element" in p for p in pm.problems(mapping, self.keys())))
        mapping["FormA::OkButton_Click@OkButton.Click"] = {"status": "ported", "element": "ok", "test": "okWorks"}
        self.assertEqual(pm.problems(mapping, self.keys()), [])

    def test_dropped_needs_adr(self):
        mapping = pm.initial_map(self.keys())
        mapping["FormA::FormA_Shown@direct"] = {"status": "dropped"}
        self.assertTrue(any("adr" in p.lower() for p in pm.problems(mapping, self.keys())))
        mapping["FormA::FormA_Shown@direct"] = {"status": "dropped", "adr": "ADR-099"}
        self.assertEqual(pm.problems(mapping, self.keys()), [])

    def test_committed_map_is_valid(self):
        keys = pm.inventory_keys(ROOT / "docs" / "port" / "UI-INVENTORY.md")
        self.assertEqual(len(keys), 370)
        mapping = json.loads((ROOT / "app" / "parity-map.json").read_text(encoding="utf-8"))
        self.assertEqual(pm.problems(mapping, keys), [])
        ported = [k for k, v in mapping.items() if v["status"] == "ported"]
        self.assertGreaterEqual(len(ported), 10)


if __name__ == "__main__":
    unittest.main()
