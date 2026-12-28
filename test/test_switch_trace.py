"""Validate the trace reader against synthetic output, without game data."""
from pathlib import Path
import re
import subprocess
import unittest
from unittest.mock import patch

from compare_switch import MAX_TICK, generate_schedule, parse_trace, trace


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
            self.assertEqual(trace([])[132], 133)
            self.assertEqual(trace([])[-1], MAX_TICK)
        self.assertNotEqual(paths[0], paths[1])
        self.assertFalse(any(p.exists() for p in paths))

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
