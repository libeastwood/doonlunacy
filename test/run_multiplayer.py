"""Run two independent game processes on an ephemeral ENet loopback port."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

def read_trace(path):
    # retail_multiplayer_test.cpp writes a uint32 cycle and uint64 digest.
    data = path.read_bytes()
    if not re.fullmatch(rb"(0|[1-9][0-9]{0,9}) (0|[1-9][0-9]{0,19})", data):
        raise RuntimeError(f"invalid peer trace: {path.name}")
    cycle, digest = map(int, data.split())
    if cycle >= 2**32 or digest >= 2**64:
        raise RuntimeError(f"peer trace out of range: {path.name}")
    return cycle, digest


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
        # Absolute replay limit, independent of the native per-stall deadline.
        subprocess.run(command + ["guest", str(port), mode], check=True, timeout=150)
        if host.wait(timeout=115 if mode == "coop-timeout" else 10):
            raise RuntimeError("host failed")
        if read_trace(port.with_suffix(".host")) != read_trace(port.with_suffix(".guest")):
            raise RuntimeError("peer turn or game state differed")
    finally:
        if host.poll() is None:
            host.terminate()
            try:
                host.wait(timeout=5)
            except subprocess.TimeoutExpired:
                host.kill()
                host.wait(timeout=5)
