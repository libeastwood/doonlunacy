"""Run two independent game processes on an ephemeral ENet loopback port."""
from pathlib import Path
import subprocess
import sys
import tempfile
import time

executable, data, mode = sys.argv[1:]
runner = Path(__file__).with_name("run_retail_campaign.py")
with tempfile.TemporaryDirectory() as directory:
    port = Path(directory) / "port"
    command = [sys.executable, str(runner), executable, data]
    host = subprocess.Popen(command + ["host", str(port), mode])
    try:
        deadline = time.monotonic() + 30
        while not port.exists() or not port.stat().st_size:
            if host.poll() is not None or time.monotonic() > deadline:
                raise RuntimeError("host failed to publish its port")
            time.sleep(.02)
        subprocess.run(command + ["mismatched-guest", str(port), mode], check=True, timeout=15)
        subprocess.run(command + ["guest", str(port), mode], check=True, timeout=55)
        if host.wait(timeout=115 if mode == "coop-timeout" else 10):
            raise RuntimeError("host failed")
        if port.with_suffix(".host").read_text() != port.with_suffix(".guest").read_text():
            raise RuntimeError("peer turn or game state differed")
    finally:
        if host.poll() is None:
            host.terminate()
            host.wait()
