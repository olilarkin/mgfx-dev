"""Download and smoke-test the English p5js.org examples with native MGFX."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha1, sha256
from html import escape
import json
import os
from pathlib import Path
import re
import subprocess
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[2] / "build" / "official-p5"
REPO = "processing/p5.js-website"
REV = "1648d3ddc25e2b34adb971d766ac1fa22833166e"
INDEX_HASH = "5fed39718e28e6b15d16ce4ecf075b9e193e77f1b88a27cc8cccfed59d9ef037"


def fetch(url):
    with urlopen(Request(url, headers={"User-Agent": "MGFX-p5-examples"}), timeout=45) as response:
        return response.read()


def prepare():
    ROOT.mkdir(parents=True, exist_ok=True)
    index = ROOT / "tree.json"
    if not index.exists():
        index.write_bytes(fetch(f"https://api.github.com/repos/{REPO}/git/trees/{REV}?recursive=1"))
    tree = json.loads(index.read_bytes())["tree"]
    paths = {entry["path"]: entry["sha"] for entry in tree}
    digest = "\n".join(sorted(f"{key} {value}" for key, value in paths.items()))
    if sha256(digest.encode()).hexdigest() != INDEX_HASH:
        raise ValueError(f"Unexpected source index in {index}")

    def blob(path, target):
        data = target.read_bytes() if target.exists() else fetch(
            f"https://raw.githubusercontent.com/{REPO}/{REV}/{path}")
        if sha1(b"blob %d\0" % len(data) + data).hexdigest() != paths[path]:
            raise ValueError(f"Unexpected content for {path} in {target}")
        if not target.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        return data

    examples = {}
    for path in paths:
        match = re.fullmatch(r"src/content/examples/en/\d+_([^/]+)/\d+_([^/]+)/code\.js", path)
        if match:
            slug = "-".join(match.groups()).replace("_", "-")
            examples[slug] = path

    def sketch(slug):
        return blob(examples[slug], ROOT / slug / "sketch.js").decode()

    with ThreadPoolExecutor(5) as pool:
        for slug, code in zip(examples, pool.map(sketch, examples)):
            for name in set(re.findall(r"""['"]/assets/([\w.-]+)['"]""", code)):
                data = blob(f"public/assets/{name}", ROOT / "assets" / name)
                target = ROOT / slug / "assets" / name
                target.parent.mkdir(exist_ok=True)
                target.write_bytes(data)
    return examples


def render(exe, slug):
    from PIL import Image

    folder = ROOT / slug
    image = folder / "frame.png"
    image.unlink(missing_ok=True)
    mode = "--p5-sound" if slug.startswith("Sound-") else "--p5"
    cmd = [exe, mode, "--headless", "--no-hidpi", "--frames", "18",
           "--screenshot", image, folder / "sketch.js"]
    env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_CAMERA_DRIVER="dummy")
    try:
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=120, env=env)
        log = result.stdout.decode(errors="replace")
        message = next((line[:240] for line in log.splitlines() if re.search(
            r"\[JS Error\]|\[ERROR\]|Assertion:|Error: |Failed to load|\[WARN\]", line)), "")
        if result.returncode == 1 and "[JS Error]" in log:
            status = "diagnostic"
            message = f"Exit 1 {message}"
        elif result.returncode:
            status = "process failure"
            message = f"Exit {result.returncode} {message}"
        elif message:
            status = "diagnostic"
        elif not image.exists():
            status = "missing"
        else:
            with Image.open(image) as frame:
                varied = any(a != b for a, b in frame.convert("RGB").getextrema())
            status = "rendered" if varied else "solid"
    except subprocess.TimeoutExpired as e:
        status, message = "timeout", "Exceeded 120 seconds"
        log = (e.stdout or b"").decode(errors="replace") + "\n" + message
    (folder / "log.txt").write_text(log, encoding="utf-8")
    print(slug, status, message, flush=True)
    return dict(slug=slug, status=status, message=message)


def report(rows):
    counts = Counter(row["status"] for row in rows)
    summary = " · ".join(f"{n} {key}" for key, n in counts.items())
    print(summary, ROOT / "report.html")
    (ROOT / "results.json").write_text(json.dumps(rows, indent=2), encoding="utf-8")
    html = [f"""<!doctype html><meta charset="utf-8"><title>MGFX | p5.js gallery</title>
<style>body{{font:16px system-ui;margin:3%;background:#15171c;color:white}}
main{{display:grid;grid-template-columns:repeat(auto-fill,minmax(280px,1fr));gap:20px}}
article{{background:#242730;padding:14px;overflow-wrap:anywhere}} a{{color:#8cdcff}}
img{{width:100%;height:230px;object-fit:contain}} small{{color:#ffbdaa}}</style>
<h1>MGFX · {len(rows)} p5.js examples</h1><h2>{summary}</h2>
<p>18 frames per sketch. Rendered means a nonuniform screenshot and no detected diagnostics.
Input, audio and visual fidelity are unverified. <a href="https://github.com/{REPO}/tree/{REV}">Source snapshot</a></p><main>"""]
    for row in rows:
        slug = row["slug"]
        html.append(f'<article><a href="https://p5js.org/examples/{slug}/">{slug}</a>'
                    f'<p>{row["status"]} · <a href="{slug}/log.txt">log</a> · '
                    f'<a href="{slug}/sketch.js">code</a></p>')
        if (ROOT / slug / "frame.png").exists() and row["status"] in ("rendered", "solid"):
            html.append(f'<a href="{slug}/frame.png"><img src="{slug}/frame.png"></a>')
        html.append(f'<small>{escape(row["message"])}</small></article>')
    (ROOT / "report.html").write_text("\n".join(html) + "</main>", encoding="utf-8")
    return any(counts[key] for key in ("process failure", "missing", "timeout", "diagnostic"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--prepare", action="store_true", help="only download and verify sources")
    args = parser.parse_args()
    exe = args.executable.resolve(strict=True)
    examples = prepare()
    print(f"Verified {len(examples)} sketches")
    if not args.prepare:
        if os.name == "nt":
            import ctypes
            # Keep crash dialogs from blocking unattended child processes.
            ctypes.windll.kernel32.SetErrorMode(3)
        with ThreadPoolExecutor(3) as pool:
            rows = list(pool.map(lambda slug: render(exe, slug), examples))
        raise SystemExit(report(rows))
