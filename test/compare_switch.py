"""Replay identical native orders with isolated saves and compare every tick."""
import subprocess
import sys
from pathlib import Path


def trace(mode):
    run = Path(__file__).with_name("run_retail_campaign.py")
    output = subprocess.check_output([sys.executable, run, *sys.argv[1:], "trace", mode], text=True)
    print(mode, *(line for line in output.splitlines() if line.startswith("enhanced frames")))
    return [line for line in output.splitlines() if line.startswith("digest ")]


def main():
    classic, switched = trace("classic"), trace("switch")
    if len(classic) != 96 or len(switched) != 96:
        raise RuntimeError(f"missing ticks: {len(classic)}, {len(switched)}")
    for left, right in zip(classic, switched):
        if left != right:
            raise RuntimeError(f"divergence: {left} vs {right}")
    print("96 matching ticks including tax orders and checkpoint round trip", classic[-1])


if __name__ == "__main__":
    main()
