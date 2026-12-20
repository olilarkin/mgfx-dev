"""Install p5 next to js_canvas_demo, optionally run upstream tests in MGFX."""
import argparse
import hashlib
import json
import math
import os
import shutil
import struct
import subprocess
import tarfile
import tempfile
import urllib.request
import wave
from pathlib import Path

VERSION = "1.11.11"
ROOT = Path(__file__).resolve().parent
TESTS = ROOT / "tests"
CACHE = ROOT.parents[1] / "build" / "p5-tests"
PACKAGES = {
    "p5": (f"https://registry.npmjs.org/p5/-/p5-{VERSION}.tgz",
           "a79befb5295de4db3e216a7f56341fc95f4d5ab02f1556d7697858da0f5ddf92"),
    "p5-tests": (f"https://codeload.github.com/processing/p5.js/tar.gz/refs/tags/v{VERSION}",
                 "ac704ae6e5fc29e81a641e4a01f3016e789246457d92729d06e4b1a2fac5bdb0"),
    "mocha": ("https://registry.npmjs.org/mocha/-/mocha-10.8.2.tgz",
              "59884ed98aaeaae5bb7ea50be87917e66a77237554106a5d467ce884e2e7293b"),
    "chai": ("https://registry.npmjs.org/chai/-/chai-4.5.0.tgz",
             "985b8f39fc5e17cc7444571b05f3ed88a29adf3cc4550da08f344c75c1fa979f"),
}


def launcher(exe):
    """The command that runs a script: js_canvas_demo takes it directly, the CLI after `run`."""
    return [exe, "run"] if Path(exe).stem == "mgfx" else [exe]


def archive(name):
    url, digest = PACKAGES[name]
    path = CACHE / (name + ".tgz")
    if not path.exists():
        print("Downloading", url, flush=True)
        data = urllib.request.urlopen(url, timeout=60).read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Checksum mismatch for {url}")
        path.write_bytes(data)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Checksum mismatch for {path}")
    return tarfile.open(path)


# Run groups in fresh contexts. Some unit files modify p5.prototype or install
# global hooks and create instances at file scope, even before Mocha starts.
GROUPS = {
    "math": "math utilities webgl/p5.Matrix",
    "drawing": "color core/2d_primitives core/curves core/attributes core/vertex core/transform core/p5.Graphics core/rendering core/version",
    "events": "events core/p5.Element core/environment core/structure",
    "data": "data io/loadJSON io/loadBytes io/loadStrings io/loadTable io/loadImage",
    "files": "io/files io/loadShader io/loadModel",
    "images": "image/pixels image/p5.Image image/filters",
    "loading": "image/loading",
    "text": "typography",
    "lifecycle": "core/main core/preload",
}


def run_tests(exe, groups):
    for script, marker in [("smoke.js", b"P5 SMOKE PASS"), ("resize.js", b"P5 RESIZE PASS")]:
        smoke = subprocess.run([*launcher(exe), "--p5", "--headless", "--frames", "12", TESTS / script],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        if smoke.returncode or marker not in smoke.stdout or b"[JS Error]" in smoke.stdout:
            raise RuntimeError(smoke.stdout.decode(errors="replace"))
        print(marker.decode(), flush=True)
    test = CACHE / "test"
    prefix = f"p5.js-{VERSION}/test/"
    with archive("p5-tests") as tar:
        for entry in tar:
            if not entry.isfile() or not entry.name.startswith(prefix):
                continue
            name = entry.name[len(prefix):]
            if name.startswith(("unit/", "js/")) or name == "manual-test-examples/p5.Font/acmesa.ttf":
                path = test / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(tar.extractfile(entry).read())

    sources = []
    for package in ("mocha", "chai"):
        with archive(package) as tar:
            sources.append(tar.extractfile(f"package/{package}.js").read().decode())
    sources.append((TESTS / "mocha.js").read_text(encoding="utf-8"))
    for name in ("sinon", "chai_helpers", "p5_helpers"):
        sources.append((test / "js" / (name + ".js")).read_text(encoding="utf-8"))

    incomplete = []
    totals = dict(passes=0, pending=0, failures=0)
    for group in groups:
        files = []
        for name in GROUPS[group].split():
            path = test / "unit" / name
            files.extend(sorted(path.glob("*.js")) if path.is_dir() else [Path(str(path) + ".js")])
        # Each upstream file has its own top-level lexical declarations.
        cases = ["{\n" + p.read_text(encoding="utf-8") + "\n}" for p in files]
        script = test / (group + ".js")
        script.write_text("\n;\n".join(sources + cases + [
            "mocha.run(() => setTimeout(_window_close, 5)); delete window.setup;"
        ]), encoding="utf-8")
        log = CACHE / (group + ".log")
        try:
            with log.open("wb") as output:
                result = subprocess.run(
                    [*launcher(exe), "--p5", "--no-hidpi", "--headless", "--frames", "2000", script],
                    stdout=output, stderr=subprocess.STDOUT, timeout=60)
        except subprocess.TimeoutExpired:
            incomplete.append(group)
            print(f"{group} timed out, see {log}", flush=True)
            continue
        lines = log.read_text(encoding="utf-8", errors="replace").splitlines()
        for line in lines:
            if line.startswith("FAIL "):
                print(line)
        stats = next((json.loads(s[7:]) for s in lines if s.startswith("RESULT ")), None)
        if result.returncode or not stats:
            incomplete.append(group)
            print(f"{group} incomplete, see {log}", flush=True)
            continue
        print(group, stats, flush=True)
        for key in totals:
            totals[key] += stats[key]
    print("Total", totals)
    if incomplete:
        print("Incomplete groups", incomplete)
    return int(bool(totals["failures"] or incomplete))


def test_sound(exe):
    def smoke(script, marker):
        result = subprocess.run([*launcher(exe), "--p5-sound", "--headless", "--frames", "100", script],
                                env=dict(os.environ, SDL_AUDIO_DRIVER="dummy"), timeout=30,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        print(result.stdout.decode(errors="replace"), flush=True)
        return (result.returncode == 0 and marker in result.stdout and
                not any(err in result.stdout for err in (b"[JS Error]", b"Assertion:", b"[ERROR]")))

    if not smoke(TESTS / "sound_smoke.js", b"P5 SOUND PASS"):
        return False
    with tempfile.TemporaryDirectory(dir=CACHE) as directory:
        script = Path(directory) / "media_smoke.js"
        script.write_bytes((TESTS / script.name).read_bytes())
        with wave.open(str(script.with_name("tone.wav")), "wb") as wav:
            wav.setparams((1, 2, 24000, 0, "NONE", ""))
            samples = (int(3000 * math.sin(math.tau * 440 * i / 24000)) for i in range(14400))
            wav.writeframes(struct.pack("<14400h", *samples))
        return smoke(script, b"P5 MEDIA PASS")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, help="path to the built js_canvas_demo executable")
    parser.add_argument("--test", nargs="*", metavar="GROUP", help="run all groups or specify " + ", ".join(GROUPS))
    parser.add_argument("--test-sound", action="store_true", help="test p5.sound with SDL dummy input and output")
    args = parser.parse_args()
    for group in args.test or []:
        if group not in GROUPS:
            parser.error(f"Unknown test group {group}")
    exe = args.executable.resolve(strict=True)
    scripts = exe.parent / "js_canvas_scripts"
    if exe.parent.name == "MacOS":
        scripts = exe.parent.parent / "Resources" / "js_canvas_scripts"
    target = scripts / "p5" / "p5.min.js"
    if not (target.parent / "host.js").exists():
        parser.error("Build js_canvas_demo first (missing p5/host.js)")
    CACHE.mkdir(parents=True, exist_ok=True)
    with archive("p5") as tar:
        target.write_bytes(tar.extractfile("package/lib/p5.min.js").read())
        addon = target.with_name("p5.sound.js")
        addon.write_bytes(tar.extractfile("package/lib/addons/p5.sound.js").read())
    # The optional comparison probes render their WAVs outside the app.
    sketches = target.parent / "sketches"
    probes = CACHE.parent / "wa"
    if sketches.is_dir() and all((probes / name).is_file() for name in ("lab.wav", "rust.wav")):
        for name in ("lab.wav", "rust.wav"):
            shutil.copyfile(probes / name, sketches / name)
    print("Installed", target, "and", addon, flush=True)
    if args.test_sound and not test_sound(exe):
        return 1
    if args.test is not None:
        return run_tests(exe, args.test or GROUPS)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
