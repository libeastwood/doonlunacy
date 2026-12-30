"""Exercise the actual file protocol without game data or a display."""
import pathlib
import subprocess
import sys
import tempfile

producer, godot, project = sys.argv[1:4]
screen = sys.argv[4:] == ["--screen"]
display = ["--display-driver", "x11", "--audio-driver", "Dummy"] if screen else ["--headless"]
with tempfile.TemporaryDirectory() as folder:
    # A reconnect must ignore a frame left behind by an earlier reader.
    pathlib.Path(folder, "frame").write_text("{}")
    with subprocess.Popen([producer, folder]) as writer:
        try:
            subprocess.run([godot, *display, "--path", project, "--script",
                            "res://tests/sdl_observer_test.gd", "--",
                            "--observe-sdl=" + folder, "--synthetic", "--pixels" if screen else "--logic"], check=True, timeout=30)
            if writer.wait(timeout=3):
                raise RuntimeError("Observer writer failed")
        finally:
            if writer.poll() is None:
                writer.kill()
