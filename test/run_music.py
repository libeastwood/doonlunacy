"""Test the stock and opt-in playlists with synthetic or local resources."""
import os
import pathlib
import runpy
import subprocess
import sys
import tempfile

playlist = pathlib.Path(__file__).resolve().parents[1] / "python" / "music.py"


def songs(xmi):
    os.environ["DOONLUNACY_CAMPAIGN_XMI"] = "1" if xmi else "0"
    music = runpy.run_path(str(playlist))["music"]
    entries = []
    for mode in ("intro", "peace", "attack", "win", "lose"):
        if not music[mode]:
            raise ValueError(f"Empty playlist for {mode}")
        entries.extend(music[mode])
    return entries


stock, alternate = songs(False), songs(True)
for original, replacement in zip(stock, alternate, strict=True):
    name, track = original
    expected = original if original == ("SOUND:DUNE10.ADL", 2) else (name[:-4] + ".XMI", track)
    if replacement != expected:
        raise ValueError(f"Unexpected campaign mapping {original} -> {replacement}")

if len(sys.argv) == 3:
    pak = next(p for p in pathlib.Path(sys.argv[2]).iterdir() if p.name.upper() == "SOUND.PAK")
    args = [str(x) for pair in stock + alternate for x in pair]
    subprocess.run([sys.argv[1], "--pak", str(pak), *args], check=True)
else:
    args = [str(x) for pair in stock for x in pair]
    with tempfile.TemporaryDirectory() as directory:
        bank = pathlib.Path(directory) / "test.ibk"
        # Same registers as the generic voice, transposed up an octave.
        patch = bytes.fromhex("01 01 3f 00 f2 f2 77 77 00 00 01 00 0c 00 00 00")
        bank.write_bytes(b"IBK\x1a" + patch * 128 + bytes(9 * 128))
        subprocess.run([sys.argv[1], str(bank), *args], check=True)
