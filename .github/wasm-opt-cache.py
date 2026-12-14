#!/usr/bin/env python3
"""Cache Emscripten's in-place release optimization, one entry per output."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys

tool = Path(os.environ["EMSDK"]) / "upstream/bin/wasm-opt"
args = sys.argv[1:]
# Pass probes and commands with additional inputs/outputs through unchanged.
index = args.index("-o") if "-o" in args else -1
if (index < 1 or index + 1 >= len(args) or args[index - 1] != args[index + 1]
        or not args[index - 1].endswith(".wasm") or "-O3" not in args
        or any("source-map" in arg for arg in args)):
    os.execv(tool, [str(tool), *args])

target = Path(args[index - 1])
digest = hashlib.sha256(tool.read_bytes())
digest.update(b"\0".join(map(os.fsencode, args)))
digest.update(b"\0")
digest.update(target.read_bytes())

cache = Path(os.environ["WASM_OPT_CACHE"]) / target.name
stamp = cache.with_suffix(".sha256")
if cache.exists() and stamp.exists() and stamp.read_text() == digest.hexdigest():
    print(f"wasm-opt cache hit: {target}", file=sys.stderr)
    shutil.copyfile(cache, target)
else:
    subprocess.run([tool, *args], check=True)
    cache.parent.mkdir(parents=True, exist_ok=True)
    stamp.unlink(missing_ok=True)
    shutil.copyfile(target, cache)
    stamp.write_text(digest.hexdigest())
