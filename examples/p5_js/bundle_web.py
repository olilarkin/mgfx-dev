"""Bundle the p5.js sketches as modules for the browser runtime (make web-sketches).

A module runs in strict mode, but p5.js and its sketches are classic scripts. So each
one is kept as a string and run with an indirect eval, with the wrappers that loadP5
in tools/cli/script_runner.cpp puts around them.
"""
import json
import sys
from pathlib import Path

from p5 import CACHE, ROOT, archive

HOST = ROOT.parents[1] / "tools" / "cli" / "p5"
# Left out: compare.js (needs generated WAVs), recorder.js (needs a microphone)
# and webgl.js (scripts have no WebGL in a browser)
SKETCHES = {"contours": False, "gallery": False, "synth": True}  # name: uses p5.sound


def run(*sources):
    return "".join(f"(0, eval)({json.dumps(source)});\n" for source in sources)


def main():
    out = Path(sys.argv[1])
    (out / "lib").mkdir(parents=True, exist_ok=True)
    CACHE.mkdir(parents=True, exist_ok=True)

    def write(name, text):
        (out / name).write_text(text, encoding="utf-8")

    with archive("p5") as tar:
        def read(name):
            return tar.extractfile("package/" + name).read().decode()
        library = read("lib/p5.min.js")
        sound = read("lib/addons/p5.sound.min.js")
        write("lib/LICENSE", read("license.txt"))

    write("lib/p5.js", run(
        (HOST / "host.js").read_text(encoding="utf-8"),
        "(function(window, self, Intl){\n" + library +
        "\nif (typeof p5 === 'function') window.p5 = p5;"
        "\n}).call(globalThis, globalThis, globalThis, __p5Intl);") +
        # p5.js looks for a global sketch once it has loaded: let it finish before one starts
        "await new Promise(resolve => setTimeout(resolve, 0));\n")
    write("lib/p5.sound.js", "import './p5.js';\n" + run(
        (HOST / "sound.js").read_text(encoding="utf-8"),
        "(function(window, self){\n" + sound + "\n}).call(globalThis, globalThis, globalThis);"))

    for name, with_sound in SKETCHES.items():
        source = (ROOT / "sketches" / (name + ".js")).read_text(encoding="utf-8")
        library_module = "p5.sound" if with_sound else "p5"
        write(name + ".js", f"import './lib/{library_module}.js';\n" + run(
            "__installP5Resize();\n(function(window, self){\n" + source +
            "\n__startP5(name => eval(name)); }).call(globalThis, globalThis, globalThis);"))


main()
