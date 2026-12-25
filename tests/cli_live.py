"""Exercise real file edits in a hidden GPU window. Run with python3 tests/cli_live.py CLI."""
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest

CLI = Path(sys.argv.pop(1)).resolve()


class Live(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="mgfx live ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.lines = queue.Queue()
        self.log = []

    def edit(self, name, text):
        tmp = self.root / "new"
        tmp.write_text(text, encoding="utf-8")
        tmp.replace(self.root / name)

    def launch(self, name, *flags):
        proc = subprocess.Popen([CLI, "run", name, *flags, "--headless", "--frames", "3600",
                                 "--width", "128", "--height", "128", "--diagnostics=json"],
                                cwd=self.root, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                encoding="utf-8")
        self.proc = proc

        def drain():
            for line in proc.stderr:
                self.lines.put(line)
            self.lines.put(None)

        reader = threading.Thread(target=drain, daemon=True)
        reader.start()

        def stop():
            if proc.poll() is None:
                proc.terminate()
                proc.wait(5)
            reader.join(5)
            proc.stdout.close()
            proc.stderr.close()

        self.addCleanup(stop)

    def expect(self, message, code="console"):
        deadline = time.monotonic() + 12
        while True:
            try:
                line = self.lines.get(timeout=max(0, deadline - time.monotonic()))
            except queue.Empty:
                self.fail(("Timed out", message, self.log[-12:]))
            if line is None:
                self.fail(("Exited early", self.proc.wait(), message, self.log[-12:]))
            self.log.append(line)
            if not line.startswith("{"):
                continue
            item = json.loads(line)
            if item["code"] == code and message in item["message"]:
                return item
            if item["severity"] == "error":
                self.fail(item)

    def test_webgpu_scopes(self):
        # The old and candidate runtimes share a native device during --live.
        setup = """
            const device = await (await navigator.gpu.requestAdapter()).requestDevice();
            device.pushErrorScope('validation');
        """
        self.edit("main.js", setup + """
            device.createShaderModule({code: 'invalid WGSL'});
            device.pushErrorScope('out-of-memory');
            const save = globalThis._mgfxSaveLive;
            globalThis._mgfxSaveLive = () => {
                requestAnimationFrame(async () => {
                    if (await device.popErrorScope() !== null ||
                        !(await device.popErrorScope() instanceof GPUValidationError))
                        throw Error('lost scopes on rollback');
                    device.pushErrorScope('validation');
                    console.warn('rolled back');
                });
                return save();
            };
            requestAnimationFrame(() => console.warn('original'));
        """)
        self.launch("main.js", "--live")
        self.expect("original")
        self.edit("main.js", setup + "throw Error('reject edit');")
        self.expect("reject edit", "javascript")
        self.expect("rolled back")
        self.edit("main.js", setup + """
            device.createShaderModule({code: 'invalid WGSL'});
            requestAnimationFrame(() => requestAnimationFrame(async () => {
                if (!(await device.popErrorScope() instanceof GPUValidationError))
                    throw Error('lost replacement scope');
                console.warn('replacement');
                window.close();
            }));
        """)
        self.expect("replacement")
        self.assertEqual(self.proc.wait(5), 0)

    def test_live(self):
        self.edit("preset.json", '{"speed": 2, "removed": 1}')
        self.edit("lib.js", "export const value = 12;")
        self.edit("main.js", """
            import {value} from './lib.js';
            const speed = mgfx.param('speed', {default: 1, max: 10});
            mgfx.param('removed', {default: 0});
            if (speed.value !== (value === 12 ? 2 : 7.5)) throw Error('preset or reload');
            const s = mgfx.state('sim', () => ({n: 0, x: new Float32Array([1,2,3])}));
            s.tail = s.x.subarray(1);
            s.self = s;
            function draw(t) {
                if (++s.n === 1) {
                    speed.value = 7.5;
                    s.x[1] = 41;
                    s.start = t;
                    console.warn('started');
                }
                if (!(s.n % 10)) console.warn('running ' + value);
                requestAnimationFrame(draw);
            }
            requestAnimationFrame(draw);
        """)
        self.launch("main.js", "--live", "--params", "preset.json", "--save-params", "out.json")
        self.expect("started")
        self.edit("lib.js", "export const value = ;")
        self.expect("SyntaxError", "javascript")
        self.expect("running 12")
        self.edit("lib.js", "export const value = 15;")
        self.expect("running 15")
        self.edit("main.js", """
            const p = mgfx.param('speed', {default: 0, max: 10});
            const s = mgfx.state('sim', () => {throw Error('lost sim')});
            if (p.value !== 7.5 || s.n < 10) throw Error('lost progress');
            p.value = 0;
            s.x[1] = 99;
            requestAnimationFrame(() => {throw Error('bad frame')});
        """)
        self.expect("bad frame", "javascript")
        self.expect("running 15")
        self.edit("main.js", "throw Error('bad setup')")
        self.expect("bad setup", "javascript")
        self.expect("running 15")
        self.edit("main.js", """
            const p = mgfx.param('speed', {default: 4, min: 1, max: 6});
            const fresh = mgfx.param('fresh', {default: 0.25});
            const s = mgfx.state('sim', () => {throw Error('lost sim')});
            if (+p !== 6 || +fresh !== 0.25) throw Error('schema');
            if (s !== s.self || !(s.x instanceof Float32Array) || s.tail[0] !== 41 ||
                s.x.buffer !== s.tail.buffer || s.tail.length !== 2) throw Error('bad clone');
            requestAnimationFrame(t => {
                if (t <= s.start) throw Error('clock');
                mgfx.params.reset();
                if (+p !== 4) throw Error('reset');
                console.warn('finished');
                window.close();
            });
        """)
        self.expect("finished")
        self.assertEqual(self.proc.wait(5), 0)
        self.assertEqual(self.proc.stdout.read().count("Reloaded: "), 2)
        self.assertEqual(json.loads((self.root / "out.json").read_text()), {"speed": 4, "fresh": .25})

    def test_removed_keys_and_unsupported_values(self):
        self.edit("main.js", """
            mgfx.param("gain", {default: 0}).value = 1;
            mgfx.state("counter", () => ({n: 1}));
            mgfx.state("callbacks", () => ({tick() {}}));
            requestAnimationFrame(() => console.warn("ready"));
        """)
        self.launch("main.js", "--live")
        self.expect("ready")
        self.edit("main.js", """
            const fresh = mgfx.state("callbacks", () => ({reset: true}));
            if (!fresh.reset) throw Error("unsupported key");
            requestAnimationFrame(() => console.warn("removed"));
        """)
        self.expect("Resetting mgfx.state callbacks")
        self.expect("removed")
        self.edit("main.js", """
            const gain = mgfx.param("gain", {default: 0.3});
            const counter = mgfx.state("counter", () => ({n: 2}));
            if (+gain !== 0.3 || counter.n !== 2) throw Error("stale state");
            requestAnimationFrame(() => { console.warn("fresh"); window.close(); });
        """)
        self.expect("fresh")
        self.assertEqual(self.proc.wait(5), 0)

    @unittest.skipUnless(os.getenv("MGFX_ESBUILD") or shutil.which("esbuild"), "requires esbuild")
    def test_typescript(self):
        self.edit("lib.ts", "export const revision: number = 1;")
        self.edit("main.ts", """
            import {revision} from "./lib";
            const s = mgfx.state("counter", () => ({n: 0}));
            requestAnimationFrame(() => {
                console.warn("ts " + revision + " " + ++s.n);
                if (revision === 2) window.close();
            });
        """)
        self.launch("main.ts", "--live")
        self.expect("ts 1 1")
        self.edit("lib.ts", "export const revision: number = ;")
        self.expect("", "compile")
        self.edit("lib.ts", "export const revision: number = 2;")
        self.expect("ts 2 2")
        self.assertEqual(self.proc.wait(5), 0)

    def test_watch_resets(self):
        self.edit("main.js", """
            mgfx.state('v', () => ({n: 1}));
            requestAnimationFrame(() => console.warn('ready'));
        """)
        self.launch("main.js", "--watch")
        self.expect("ready")
        self.edit("main.js", """
            const v = mgfx.state('v', () => ({n: 2}));
            requestAnimationFrame(() => { console.warn('watch ' + v.n); window.close(); });
        """)
        self.expect("watch 2")
        self.assertEqual(self.proc.wait(5), 0)


if __name__ == "__main__":
    unittest.main()
