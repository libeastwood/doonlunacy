"""Check the native model IDs against the simulation and Godot registries."""
import ast
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def entries(module, key):
    tree = ast.parse((ROOT / "python" / (module + ".py")).read_text())
    for node in tree.body:
        if isinstance(node, ast.Assign) and getattr(node.targets[0], "id", "") == key:
            return {name.value: getattr(kind, "id", name.value)
                    for name, kind in zip(node.value.keys, node.value.values)}
    raise ValueError(f"missing registry {module}.{key}")


class Catalog(unittest.TestCase):
    def test_wire_ids(self):
        expected = entries("units", "units") | entries("structures", "structures")
        expected.update(entries("city", "buildings"))
        expected["City Airplane"] = "CityAirplane"
        header = (ROOT / "include/LiveModel.h").read_text()
        names = re.findall(r'^    "([^"]+)",$', header, re.M)
        mapping = re.findall(r'if \(name == "([^"]+)"\) return (\d+);', header)
        self.assertEqual({key: names[int(i)] for key, i in mapping}, expected)
        self.assertEqual(len(set(names)), len(names))
        self.assertEqual(set(names), set(expected.values()))
        catalog = (ROOT / "godot/live_catalog.gd").read_text()
        extra = json.loads(catalog.split("const TYPES := ", 1)[1].splitlines()[0])
        view = (ROOT / "godot/live_view.gd").read_text()
        rigs = json.loads(view.split("const MODELS := ", 1)[1].splitlines()[0])
        self.assertEqual([name.lower() for name in names[:4]], rigs)
        self.assertEqual(names[4:], extra)


if __name__ == "__main__":
    unittest.main()
