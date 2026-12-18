"""Integration tests for the installed mgfx CLI. No display or GPU required."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

CLI = Path(sys.argv.pop(1)).resolve()
ENV = dict(os.environ, SDL_VIDEO_DRIVER="invalid-mgfx-driver", DISPLAY="", WAYLAND_DISPLAY="")


class Tools(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="mgfx tests ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.write("main.js", """
            let clicked = false;
            canvas.addEventListener("mousedown", () => clicked = true);
            function draw(ms) {
                ctx.fillStyle = clicked ? "#00ff00" : "#ff0000";
                ctx.fillRect(0, 0, canvas.width, canvas.height);
                requestAnimationFrame(draw);
            }
            requestAnimationFrame(draw);
        """)

    def write(self, name, content):
        (self.root / name).write_text(content, encoding="utf-8")

    def cli(self, *args, status=0):
        proc = subprocess.run([CLI, *args], cwd=self.root, env=ENV, capture_output=True,
                              timeout=30, encoding="utf-8")
        self.assertEqual(proc.returncode, status, (args, proc.stdout, proc.stderr))
        return proc

    def test_seed_and_clock(self):
        self.write("clock.js", """
            let fired = false;
            setTimeout(() => fired = true, 55);
            function draw(t) {
                if (performance.now() !== t || performance.timeOrigin !== 0 ||
                    new Date().getTime() !== Math.floor(t) || Date.now() !== Math.floor(t) ||
                    new Date(123).getTime() !== 123 || fired !== (t >= 55)) throw Error("clock");
                console.log(t, Math.random());
                ctx.fillStyle = Math.random() > .5 ? "blue" : "red";
                ctx.fillRect(0, 0, 4, 4);
                requestAnimationFrame(draw);
            }
            requestAnimationFrame(draw);
        """)
        args = ["render", "clock.js", "--fps", "20", "--time", ".075", "-o", "frame.png"]
        first = self.cli(*args, "--seed", "42").stdout
        image = (self.root / "frame.png").read_bytes()
        self.assertEqual(first, self.cli(*args, "--seed", "42").stdout)
        self.assertEqual(image, (self.root / "frame.png").read_bytes())
        self.assertNotEqual(first, self.cli(*args, "--seed", "43").stdout)
        self.assertEqual([float(s.split()[0]) for s in first.splitlines() if not s.startswith("SCREENSHOT")],
                         [0, 50, 75])
        for bad in [("--frames", "2"), ("--time", "-1"), ("--fps", "0"), ("--time", "nan"),
                    ("--seed", "4294967296"), ("--seed", "1foo")]:
            error = self.cli(*args, *bad, "--diagnostics=json", status=1)
            self.assertEqual(json.loads(error.stderr)["code"], "usage")

    def test_replay(self):
        self.write("click.txt", "2 mousedown 1 1 0\n")
        self.cli("compile", "main.js", "--bundle-only", "-o", "demo.bundle")
        self.cli("render", "demo.bundle", "--frames", "2", "--events", "click.txt", "-o", "a.png")
        self.cli("render", "main.js", "--frames", "2", "-o", "b.png")
        self.assertNotEqual((self.root / "a.png").read_bytes(), (self.root / "b.png").read_bytes())


if __name__ == "__main__":
    unittest.main()
