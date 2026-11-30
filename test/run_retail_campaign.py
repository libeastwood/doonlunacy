"""Run with an isolated configuration and locally supplied retail PAK files."""

import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def main():
    executable, data, *arguments = sys.argv[1:]
    config = {
        "data_dir": str(Path(data).resolve()),
        "sound": {"music_on": False, "sound_on": False},
        "debug": 0,
    }
    if arguments and arguments[0] in ("host", "guest"):
        config["game_speed"] = 5 if arguments[0] == "host" else 3
    with TemporaryDirectory() as directory:
        (Path(directory) / "config.py").write_text(f"config = {config!r}\n", encoding="utf-8")
        environment = dict(os.environ, DOONLUNACY_CONFIG_DIR=directory,
                           SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                           PYTHONDONTWRITEBYTECODE="1")
        subprocess.run([executable, *arguments], env=environment, check=True)


if __name__ == "__main__":
    main()
