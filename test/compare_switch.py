"""Compare every native simulation tick under an identical command stream."""
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

from renderer_switch_vectors import (MAX_TICK, ObservedToggle, generate_schedule,
                                     verify_observed_trace)


def parse_trace(output, schedule):
    digests, observed = [], []
    for line in output.splitlines():
        if line.lstrip().startswith(("ERROR:", "SCRIPT ERROR:", "FATAL:")):
            raise ValueError(f"renderer error: {line}")
        if line.startswith("transition"):
            match = re.fullmatch(r"transition ([0-9]+) (classic|enhanced)", line)
            if not match or int(match[1]) != len(digests) + 1:
                raise ValueError(f"invalid transition: {line}")
            observed.append(ObservedToggle(int(match[1]), match[2]))
        elif line.startswith("digest"):
            match = re.fullmatch(r"digest ([0-9]+) ([0-9]+)", line)
            if not match or int(match[1]) != len(digests) + 1 or int(match[2]) >= 2**64:
                raise ValueError(f"invalid digest: {line}")
            digests.append(int(match[2]))
    if len(digests) != MAX_TICK:
        raise ValueError(f"expected {MAX_TICK} ticks, got {len(digests)}")
    if len(set(digests)) < 2:
        raise ValueError("constant digest despite replayed tax orders")
    errors = verify_observed_trace(schedule, observed)
    if errors:
        raise ValueError(errors[0])
    return digests


def trace(schedule, journal):
    run = Path(__file__).with_name("run_retail_campaign.py")
    args = ["trace", str(MAX_TICK), *(str(v.tick) for v in schedule)]
    with TemporaryDirectory() as directory:
        path = Path(directory) / "trace.txt"
        result = subprocess.run([sys.executable, run, *sys.argv[1:], *args],
                                env=dict(os.environ, DOON_TEST_TRACE_PATH=str(path),
                                         DOON_TEST_ORDERS_PATH=str(journal)),
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=600)
        for line in result.stdout.splitlines():
            if line.lstrip().startswith(("ERROR:", "SCRIPT ERROR:", "FATAL:")):
                raise RuntimeError(line)
        if result.returncode:
            raise RuntimeError(f"native trace failed: {result.stdout[-2000:]}")
        return parse_trace(path.read_text(encoding="ascii"), schedule)


def main():
    if os.getenv("DOON_REQUIRE_VIEW") != "1":
        raise RuntimeError("real Godot view required for switch parity")
    schedule = generate_schedule()
    with TemporaryDirectory() as directory:
        journal = Path(directory) / "orders.bin"
        classic = trace([], journal)
        expected = bytearray(b"." * MAX_TICK)
        expected[9], expected[61] = ord("+"), ord("-")
        recorded = b"DLTAX1\n" + expected
        if journal.read_bytes() != recorded:
            raise RuntimeError("classic run did not record the expected tax orders")
        switched = trace(schedule, journal)
        if journal.read_bytes() != recorded:
            raise RuntimeError("replay modified the order journal")
    for tick, (left, right) in enumerate(zip(classic, switched, strict=True), 1):
        if left != right:
            raise RuntimeError(f"divergence at {tick}: {left} vs {right}")
    print(f"{MAX_TICK} matching ticks, {len(schedule)} observed transitions")


if __name__ == "__main__":
    main()
