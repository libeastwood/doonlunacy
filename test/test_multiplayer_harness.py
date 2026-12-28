"""Test the actual harness with scripted peers and no retail data or sockets."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


class MultiplayerHarness(unittest.TestCase):
    def test_peer_results(self):
        valid = "4294967295 18446744073709551615"
        with tempfile.TemporaryDirectory() as tmp:
            harness = Path(tmp) / "run_multiplayer.py"
            shutil.copyfile(Path(__file__).with_name(harness.name), harness)
            runner = harness.with_name("run_retail_campaign.py")
            runner.write_text("""
from pathlib import Path
import sys
host, guest, role, path, mode = sys.argv[1:]
port = Path(path)
if role == 'host':
    port.write_text('1234')
if role in ('host', 'guest'):
    result = host if role == 'host' else guest
    if result != 'missing':
        port.with_suffix('.' + role).write_text(result)
""", encoding="utf-8")
            cases = [(valid, valid, None), ("0 0", "0 0", None),
                     ("1 2", "1 3", "peer turn"), ("1 2", "2 2", "peer turn"),
                     ("missing", valid, "FileNotFoundError"),
                     (valid, "", "invalid peer trace")]
            for bad in ("", "  ", "enhanced", "1", "1 2 3", "-1 0", "1 2\n1 2"):
                cases.append((bad, bad, "invalid peer trace"))
            for bad in ("4294967296 0", "0 18446744073709551616"):
                cases.append((bad, bad, "out of range"))
            for host, guest, error in cases:
                with self.subTest(host=host, guest=guest):
                    result = subprocess.run(
                        [sys.executable, str(harness), host, guest, "coop"],
                        capture_output=True, text=True, timeout=10)
                    if error is None:
                        self.assertEqual(result.returncode, 0, result.stderr)
                    else:
                        self.assertNotEqual(result.returncode, 0)
                        self.assertIn(error, result.stderr)


if __name__ == "__main__":
    unittest.main()
