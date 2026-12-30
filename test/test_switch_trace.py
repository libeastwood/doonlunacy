"""Validate the trace reader against synthetic output, without game data."""
from pathlib import Path
import os
import re
import subprocess
import unittest
from unittest.mock import patch

from compare_switch import MAX_TICK, main, generate_schedule, parse_trace, trace


class SwitchTrace(unittest.TestCase):
    def test_renderer_output_cannot_corrupt_trace(self):
        paths = []

        def emit(args, *, env, **kwargs):
            path = Path(env["DOON_TEST_TRACE_PATH"])
            paths.append(path)
            path.write_text("".join(f"digest {i} {i}\n" for i in range(1, MAX_TICK + 1)),
                            encoding="ascii")
            return subprocess.CompletedProcess(args, 0, "digest 133 12Godot Engine\n34\n")

        with patch("compare_switch.subprocess.run", side_effect=emit):
            self.assertEqual(trace([], Path("unused"))[132], 133)
            self.assertEqual(trace([], Path("unused"))[-1], MAX_TICK)
        self.assertNotEqual(paths[0], paths[1])
        self.assertFalse(any(p.exists() for p in paths))

    @patch.dict(os.environ, DOON_REQUIRE_VIEW="1")
    def test_order_handoff(self):
        orders = bytearray(b"." * MAX_TICK)
        orders[9], orders[61] = ord("+"), ord("-")
        valid = b"DLTAX1\n" + orders
        for payload, rewrite in [(valid, False), (valid, True), (valid[:-1], False),
                                 (valid.replace(b"+", b"."), False), (b"", False)]:
            with self.subTest(length=len(payload), rewrite=rewrite):
                paths = []

                def simulate(schedule, journal):
                    paths.append(journal)
                    if not schedule:
                        self.assertFalse(journal.exists())
                        journal.write_bytes(payload)
                    else:
                        self.assertEqual(journal.read_bytes(), valid)
                        if rewrite:
                            journal.write_bytes(b"")
                    return range(MAX_TICK)

                with patch("compare_switch.trace", side_effect=simulate):
                    if payload == valid and not rewrite:
                        with patch("builtins.print"):
                            main()
                    else:
                        with self.assertRaisesRegex(RuntimeError, "order"):
                            main()
                self.assertEqual(len(paths), 2 if payload == valid else 1)
                self.assertEqual(paths[0], paths[-1])
                self.assertFalse(paths[0].exists())

    def test_trace_reader(self):
        schedule = generate_schedule()
        changes = {v.tick: v.expected_after for v in schedule}
        lines = []
        for tick in range(1, MAX_TICK + 1):
            if tick in changes:
                lines.append(f"transition {tick} {changes[tick]}")
            lines.append(f"digest {tick} {tick * 17}")
        text = "\n".join(lines)
        baseline = "\n".join(line for line in lines if line.startswith("digest "))
        self.assertEqual(parse_trace(text, schedule), parse_trace(baseline, []))
        for bad in ("", baseline, "ERROR: renderer failed\n" + text,
                    re.sub(r"(digest [0-9]+) [0-9]+", r"\g<1> 0", text), text.replace(" enhanced", " classic", 1),
                    text.replace("digest 2 ", "digest 1 ", 1),
                    text.replace("digest 1 17", "digest 1 18446744073709551616", 1),
                    text.replace("digest 1 17", "digest 1 17\ndigest 1 17", 1),
                    text.rsplit("\n", 1)[0], text + "\ntransition 4097 enhanced"):
            with self.assertRaises(ValueError):
                parse_trace(bad, schedule)


if __name__ == "__main__":
    unittest.main()
