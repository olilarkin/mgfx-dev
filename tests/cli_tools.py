"""Integration tests for the installed mgfx CLI. No display or GPU required."""
import base64
import gzip
import json
import os
import re
import shutil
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

    def test_sequence(self):
        self.write("click.txt", "2 mousedown 1 1 0\n")
        args = ["render", "main.js", "--events", "click.txt", "--fps", "10", "--duration", ".3"]
        self.cli(*args, "-o", "frame-{frame}.png")
        frames = sorted(self.root.glob("frame-*.png"))
        self.assertEqual([p.name for p in frames], [f"frame-{n:06}.png" for n in range(1, 4)])
        self.assertNotEqual(frames[0].read_bytes(), frames[1].read_bytes())
        self.assertEqual(frames[1].read_bytes(), frames[2].read_bytes())
        for bad in [["-o", "one.png"], ["-o", "m.gif", "--time", "1"], ["-o", "m.mp4", "--frames", "5"]]:
            self.cli(*args, *bad, status=1)

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "requires ffmpeg")
    def test_animation(self):
        for suffix in ["mp4", "gif"]:
            out = self.root / ("clip with spaces." + suffix)
            self.cli("render", "main.js", "--duration", ".3", "--fps", "10",
                     "--width", "65", "--height", "50", "-o", out)
            probe = subprocess.check_output(["ffprobe", "-v", "error", "-count_frames",
                "-show_entries", "stream=nb_read_frames", "-of", "csv=p=0", out])
            self.assertEqual(int(probe), 3)
            before = out.read_bytes()
            self.write("bad.js", "requestAnimationFrame(() => { throw Error('boom') })")
            self.cli("render", "bad.js", "-o", out, status=1)
            self.assertEqual(out.read_bytes(), before)
    def test_comparison(self):
        args = ["test", "main.js", "--reference", "base.png", "--json"]
        self.cli("render", "main.js", "-o", "base.png")
        self.assertTrue(json.loads(self.cli(*args).stdout)["passed"])
        self.write("click.txt", "1 mousedown 1 1 0\n")
        click = [*args, "--events", "click.txt"]
        result = json.loads(self.cli(*click, "--diff", "diff.png", status=1).stdout)
        self.assertEqual(result["differentPixels"], 800 * 600)
        self.assertFalse(result["passed"])
        self.assertEqual(result["maxDelta"], 255)
        self.assertTrue((self.root / "diff.png").read_bytes().startswith(b"\x89PNG"))
        self.cli(*click, "--tolerance", "255")
        self.cli(*click, "--max-different-pixels", "480000")
        self.cli(*args, "--diff", "base.png", status=1)
        self.assertIsNone(json.loads(self.cli(*args, "--width", "20", status=1).stdout)["maxDelta"])
        self.write("main.js", 'console.log("log"); throw Error("assertion failed")')
        self.assertEqual(self.cli(*args, status=1).stdout, "")
    @unittest.skipUnless(ENV.get("MGFX_ESBUILD") or shutil.which("esbuild"), "requires esbuild")
    def test_typescript(self):
        self.write("pond.ts", 'import { draw } from "./draw"; requestAnimationFrame(draw)')
        self.write("draw.ts", 'export function draw(t: number) { ctx.fillRect(0, 0, t + 1, 1) }')
        self.cli("run", "pond.ts", "--backend", "raster", "--frames", "1")
        self.cli("render", "pond.ts", "-o", "a.png")
        self.cli("test", "pond.ts", "--reference", "a.png")
        for source in ["pond.ts", "draw.ts"]:
            self.cli("compile", "pond.ts", "--bundle-only", "-o", source, status=1)
        self.cli("compile", "pond.ts", "--bundle-only", "-o", "pond.bundle")
        self.write("draw.ts", 'export function draw(t: number) {\n  throw Error("mapped")\n}')
        self.cli("test", "pond.bundle", "--reference", "a.png")
        self.cli("compile", "pond.ts", "--bundle-only", "-o", "bad.bundle")
        for entry in ["pond.ts", "bad.bundle"]:
            error = self.cli("render", entry, "-o", "b.png", "--diagnostics=json", status=1)
            record = json.loads(error.stderr)
            self.assertEqual((Path(record["file"]).name, record["line"]), ("draw.ts", 2))
        self.write("pond.ts", "let x: = 3;")
        error = self.cli("compile", "pond.ts", "--diagnostics=json", status=1)
        self.assertEqual(json.loads(error.stderr)["line"], 1)
    def test_state(self):
        self.write("state.js", """
            const a = mgfx.state('sim', () => ({x: 1}));
            a.x++;
            const b = mgfx.state('sim', () => { throw Error('ran twice') });
            if (a !== b || b.x !== 2) throw Error('identity');
            if (mgfx.state('__proto__', () => 0) !== 0) throw Error('key');
            for (const args of [['', () => 1], [42, () => 1], ['x', 2]]) {
                let rejected = false;
                try { mgfx.state(...args); } catch (e) { rejected = e instanceof TypeError; }
                if (!rejected) throw Error('invalid state arguments');
            }
        """)
        self.cli("run", "state.js", "--backend", "raster", "--frames", "1", "--diagnostics=json")

    def test_params(self):
        self.write("tunable.js", """
            const p = mgfx.param("speed", { default: 1, min: 0, max: 4 });
            if (p.value !== 2 || mgfx.params.list()[0].max !== 4) throw Error("load");
            try { mgfx.params.apply({speed: 3, missing: 1}) } catch {}
            if (p.value !== 2) throw Error("partial update");
            mgfx.params.reset();
            if (+p !== 1) throw Error("reset");
            requestAnimationFrame(() => { p.value = 3 });
        """)
        self.write("in.json", '{"speed":2}')
        args = ["tunable.js", "--params", "in.json", "--save-params", "out.json"]
        for command, more in [("render", ["-o", "a.png"]), ("run", ["--backend", "raster", "--frames", "1"]),
                              ("test", ["--reference", "a.png"])]:
            self.cli(command, *args, *more)
            self.assertEqual(json.loads((self.root / "out.json").read_text()), {"speed": 3})
            (self.root / "out.json").unlink()
        for bad in ['{"speed":5}', '{"speed":2,"typo":1}', '[]', 'not json']:
            self.write("in.json", bad)
            self.cli("render", *args, "-o", "a.png", status=1)
            self.assertFalse((self.root / "out.json").exists())
    def test_stdio(self):
        self.write("state.js", """
            console.log("loaded");
            const speed = mgfx.param("speed", {default: 1, max: 3});
            let x = 0;
            canvas.addEventListener("mousedown", () => x += 10);
            function draw() {
                x += speed.value;
                ctx.fillRect(x, 0, 1, 1);
                requestAnimationFrame(draw);
            }
            requestAnimationFrame(draw);
            mgfx.inspect = () => ({x});
        """)
        self.write("bad.js", 'requestAnimationFrame(() => { throw Error("boom"); });')
        requests = ["{"]
        def call(method, **params):
            requests.append(json.dumps(dict(jsonrpc="2.0", id=str(len(requests)), method=method, params=params)))
        call("inspect")
        call("load", path="state.js", width=64, fps=10, seed=5)
        call("step")
        call("set", values={"speed": 99})
        call("set", values={"speed": 2})
        call("input", event="mousedown 1 1 0")
        call("step", frames=2)
        call("inspect")
        call("capture", path="live.png")
        call("reload")
        call("inspect")
        call("input", event="invalid")
        call("unknown")
        call("load", path="bad.js")
        call("step")
        call("errors")
        call("load", path="main.js")
        requests.append('{"jsonrpc":"2.0","method":"step"}')
        call("shutdown")
        proc = subprocess.run([CLI, "serve", "--stdio"], cwd=self.root, env=ENV,
                              input="\n".join(requests) + "\n", capture_output=True, timeout=30, encoding="utf-8")
        self.assertEqual(proc.returncode, 0, (proc.stderr, proc.stdout))
        replies = [json.loads(line) for line in proc.stdout.splitlines()]
        self.assertEqual(len(replies), len(requests) - 1, replies)
        self.assertEqual([r["id"] for r in replies], [None] + [str(i) for i in range(1, 18)] + ["19"])
        self.assertEqual([r["error"]["code"] for r in replies if "error" in r],
                         [-32700, -32002, -32602, -32602, -32601, -32003], replies)
        self.assertEqual(replies[7]["result"]["timeMs"], 200)
        self.assertEqual(replies[8]["result"]["sketch"]["state"]["x"], 15)
        self.assertEqual(replies[11]["result"]["sketch"]["state"]["x"], 0)
        self.assertEqual(replies[16]["result"]["frame"], 1)
        self.assertTrue((self.root / "live.png").is_file())

    @unittest.skipUnless(ENV.get("MGFX_ESBUILD") or shutil.which("esbuild"), "requires esbuild")
    def test_typescript_loop(self):
        source = Path(__file__).resolve().parent / "sketches/loop.ts"

        def frame(seconds):
            self.cli("render", "loop.bundle", "--width", "320", "--height", "240",
                     "--fps", "1", "--time", str(seconds), "-o", "loop.png")
            return (self.root / "loop.png").read_bytes()

        self.cli("compile", source, "--root", source.parent, "--bundle-only", "-o", "loop.bundle")
        start = frame(0)
        self.assertNotEqual(start, frame(6))
        self.assertEqual(start, frame(24))

    def test_unpacked_files(self):
        for name in ("sounds/a.wav", "sounds/b.wav", "sounds/.DS_Store", "my logo.png", "unused.png"):
            (self.root / name).parent.mkdir(exist_ok=True)
            self.write(name, "x")
        self.write("lib.js", "export const logo = `./my logo.png`;")
        self.write("game.js", """
            import {logo} from './lib.js';  // don't trip over this apostrophe
            const files = ['sounds/a.wav', "res://sounds/b.wav", 'sounds/none.wav', 'game.js', 'x.y'];
        """)
        args = ["compile", "game.js", "--bundle-only", "-o", "game.bundle"]
        lines = self.cli(*args).stderr.splitlines()
        self.assertEqual(lines, [
            'mgfx: warning: game.js uses my logo.png, not included (add --include "my logo.png")',
            "mgfx: warning: game.js uses sounds/a.wav, sounds/b.wav, not included (add --include sounds)"])
        record = json.loads(self.cli(*args, "--diagnostics=json").stderr.splitlines()[0])
        self.assertEqual((record["severity"], record["code"]), ("warning", "compile"))
        self.assertEqual(self.cli(*args, "--include", "sounds", "--include", "my logo.png").stderr, "")
        bundle = (self.root / "game.bundle").read_bytes()
        self.assertIn(b"sounds/a.wav", bundle)
        self.assertNotIn(b".DS_Store", bundle)

    def test_web_export(self):
        features = json.loads(self.cli("capabilities", "--json").stdout)["features"]
        if not features["webExport"]:
            self.assertNotIn("MGFX_TEST_WEB", ENV, "expected a CLI with the browser runtime")
            error = self.cli("compile", "main.js", "-o", "page.html", status=1)
            self.assertIn("no browser runtime", error.stderr)
            self.assertFalse((self.root / "page.html").exists())
            return
        (self.root / "data").mkdir()
        self.write("lib.js", "export const text = '</script><!--';")
        self.write("a & b.js", "import {text} from './lib.js'; console.log(text);")
        self.write("data/tëst.json", "{}")
        args = ["compile", "a & b.js", "--include", "data"]
        files = {"a & b.js", "lib.js", "data/tëst.json"}

        def project(page):
            data = re.search(r'<script type="application/json" id="project">(.*?)</script>', page, re.S)
            return json.loads(data[1])

        self.cli(*args, "--web")  # a single page is the default
        page = (self.root / "a & b.html").read_text(encoding="utf-8")
        self.assertIn("<title>a &amp; b</title>", page)
        self.assertNotIn("@RUNTIME@", page)
        self.assertEqual(page.count("</script>"), 3)
        bundle = project(page)
        self.assertEqual(bundle["entry"], "a & b.js")
        self.assertEqual(set(bundle["files"]), files)
        for name, data in bundle["files"].items():
            self.assertEqual(base64.b64decode(data), (self.root / name).read_bytes())
        wasm = gzip.decompress(base64.b64decode(bundle["wasm"]))
        self.assertEqual(wasm[:4], b"\0asm")

        site = self.root / "site"
        for _ in range(2):  # the second replaces the first, and keeps other files
            self.cli(*args, "--web", "-o", "site/")
            (site / "CNAME").write_text("example.com")
            (site / "project/stale.js").write_text("")
        self.cli(*args, "--web", "-o", "site")
        self.assertEqual((site / "CNAME").read_text(), "example.com")
        self.assertEqual({p.relative_to(site / "project").as_posix()
                          for p in (site / "project").rglob("*") if p.is_file()}, files)
        self.assertEqual((site / "mgfx.wasm").read_bytes(), wasm)
        self.assertEqual(set(project((site / "index.html").read_text(encoding="utf-8"))["files"]), files)

        # Spatial audio's files are only in the pages that use it.
        resonance = {"resonance_audio.wasm", "resonance_ambient.bin", "resonance_reverberant.bin"}
        self.assertNotIn("runtime", bundle)
        self.assertFalse(any((site / name).exists() for name in resonance))
        plain = (self.root / "lib.js").read_text()
        self.write("lib.js", plain + " export const scene = ac => new ResonanceAudio(ac);")
        self.cli(*args, "--web")
        self.cli(*args, "--web", "-o", "site")
        runtime = project((self.root / "a & b.html").read_text(encoding="utf-8"))["runtime"]
        self.assertEqual(set(runtime), resonance)
        # Their licenses go with them.
        notice = (Path(__file__).parents[1] / "NOTICE.txt").read_text(encoding="utf-8")
        self.assertIn(notice, (self.root / "a & b.html").read_text(encoding="utf-8"))
        self.assertEqual((site / "resonance_audio.NOTICE.txt").read_text(encoding="utf-8"), notice)
        for name, data in runtime.items():
            self.assertEqual(gzip.decompress(base64.b64decode(data)), (site / name).read_bytes())
        self.write("lib.js", plain)
        self.cli(*args, "--web", "-o", "site")
        self.assertFalse(any((site / name).exists() for name in [*resonance, "resonance_audio.NOTICE.txt"]))

        self.cli(*args, "--web", "-o", "data", status=1)  # not an export: left alone
        self.assertTrue((self.root / "data/tëst.json").exists())
        for bad in ("--bundle-only", "--screensaver", "--upx"):
            self.cli(*args, "--web", bad, status=1)

    def test_discovery(self):
        symbols = json.loads(self.cli("docs", "--json").stdout)["symbols"]
        self.assertIn("ctx", [s["name"] for s in symbols])
        api = json.loads(self.cli("docs", "RuntimeShader", "--json").stdout)["symbols"]
        self.assertIn("drawFullscreen", api[0]["declaration"])
        self.assertIn(api[0]["declaration"], self.cli("types").stdout)
        error = self.cli("docs", "MissingSymbol", "--json", status=1)
        self.assertEqual(json.loads(error.stderr)["code"], "usage")

    def test_starter_project(self):
        self.cli("examples", status=1)
        self.cli("init", "bad", "--template", "canvas2d", status=1)
        self.assertFalse((self.root / "bad").exists())
        self.cli("init", "project")
        project = self.root / "project"
        source = project / "sketch.js"
        def preview(seconds):
            self.cli("render", source, "--width", "480", "--height", "270",
                     "--time", str(seconds), "-o", "preview.png")
            return (self.root / "preview.png").read_bytes()

        self.assertNotEqual(preview(0), preview(0.25))
        self.assertEqual((project / "mgfx.d.ts").read_text(), self.cli("types").stdout)
        self.assertIn("sketch.*", json.loads((project / "jsconfig.json").read_text())["include"])
        source.write_text("keep")
        self.cli("init", "project", status=1)
        self.assertEqual(source.read_text(), "keep")

    def test_typescript_starter(self):
        self.cli("init", "--ts", "--typescript", "bad", status=1)
        result = self.cli("init", "project", "--ts")
        self.assertIn("mgfx run sketch.ts", result.stdout)
        project = self.root / "project"
        self.assertEqual({p.name for p in project.iterdir()},
                         {"sketch.ts", "mgfx.d.ts", "tsconfig.json"})
        config = json.loads((project / "tsconfig.json").read_text())
        self.assertTrue(config["compilerOptions"]["strict"])
        self.assertEqual((project / "mgfx.d.ts").read_text(), self.cli("types").stdout)
        self.cli("init", "--typescript", "other")
        self.assertEqual((project / "sketch.ts").read_text(),
                         (self.root / "other/sketch.ts").read_text())

    @unittest.skipUnless(ENV.get("MGFX_ESBUILD") or shutil.which("esbuild"), "requires esbuild")
    def test_starter_render_matches_typescript(self):
        self.cli("init", "js")
        self.cli("init", "ts", "--ts")
        for ext in ("js", "ts"):
            self.cli("render", f"{ext}/sketch.{ext}", "--time", "0.5", "-o", f"{ext}.png")
        self.assertEqual((self.root / "js.png").read_bytes(), (self.root / "ts.png").read_bytes())

if __name__ == "__main__":
    unittest.main()
