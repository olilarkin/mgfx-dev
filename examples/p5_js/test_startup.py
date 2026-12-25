"""Check an existing p5 2.x browser bundle without installing or modifying it."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

TESTS = Path(__file__).resolve().parent / "tests"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mgfx", type=Path, help="path to the native mgfx CLI")
    parser.add_argument("bundle", type=Path, help="path to the classic p5.min.js bundle")
    parser.add_argument("--webgl", action="store_true", help="also check WebGL pixel readback")
    args = parser.parse_args()
    exe = args.mgfx.resolve(strict=True)
    cases = [("startup", "P5 STARTUP PASS 2."), ("smoke", "P5 SMOKE PASS"), ("resize", "P5 RESIZE PASS")]
    if args.webgl:
        cases.extend([("webgl_smoke", "P5 WEBGL SMOKE PASS"),
                      ("webgl_contexts", "P5 WEBGL CONTEXTS PASS"),
                      ("multiple_canvases", "P5 MULTIPLE CANVASES PASS")])
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        shutil.copyfile(args.bundle, folder / "p5.min.js")
        shutil.copyfile(TESTS / "startup.json", folder / "startup.json")
        for name, marker in cases:
            script = name + ".js"
            shutil.copyfile(TESTS / script, folder / script)
            result = subprocess.run(
                [exe, "run", script, "--p5", "--headless", "--no-hidpi", "--frames", "24",
                 "--diagnostics=json", "--screenshot", name + ".png"],
                cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30,
                env=dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_CAMERA_DRIVER="dummy"),
                text=True, errors="replace")
            log = result.stdout
            if (result.returncode or log.count(marker) != 1 or '"severity":"error"' in log
                    or not (folder / (name + ".png")).is_file()):
                raise SystemExit(f"{script} failed (exit {result.returncode})\n{log}")
            if name in ("webgl_contexts", "multiple_canvases"):
                expected = (96, 104 if name == "multiple_canvases" else 64)
                with (folder / (name + ".png")).open("rb") as png:
                    actual = struct.unpack(">II", png.read(24)[16:24])
                if actual != expected:
                    raise SystemExit(f"{script} expected {expected} screenshot, got {actual}")
            print(next(line for line in log.splitlines() if marker in line))


if __name__ == "__main__":
    main()
