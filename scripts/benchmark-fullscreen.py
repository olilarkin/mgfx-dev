#!/usr/bin/env python3
"""Benchmark visible MGFX demos one at a time on macOS and write CSV to stdout."""

import argparse
import csv
from pathlib import Path
import re
import statistics
import subprocess
import sys
import time


EXAMPLES = ("skia", "canvas", "glass_widgets", "widget", "widget_library", "offscreen3d", "triangle")
SAMPLE = re.compile(r"MGFX benchmark: (\d+x\d+) (\w+) (\w+) ([\d.]+) FPS")


def measure(exe, mode, samples):
    # --frames counts event loop iterations. AppKit's Space animation skips
    # presents, so budget extra iterations and take the last complete blocks.
    frames = 30 + 60 * (samples + 4)
    command = [str(exe), "--fullscreen", "--benchmark", "--frames", str(frames)]
    if mode == "immediate":
        command.append("--no-vsync")
    # The previous demo can exit before macOS finishes closing its Space.
    # Launching the next window during that animation can leave it windowed.
    time.sleep(1)
    output = subprocess.check_output(command, text=True)
    blocks = SAMPLE.findall(output)[-samples:]
    if len(blocks) != samples:
        raise RuntimeError(f"{exe} produced {len(blocks)} of {samples} requested samples")
    pixels = blocks[0][0]
    for size, state, actual, _ in blocks:
        if (size, state, actual) != (pixels, "fullscreen", mode):
            raise RuntimeError(f"{exe} reported {size} {state} {actual}, "
                               f"expected {pixels} fullscreen {mode}")
    # Each block contains 60 frames. Average their durations, not their FPS.
    return pixels, statistics.harmonic_mean(float(block[3]) for block in blocks)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path,
                        default=Path(__file__).resolve().parents[1] / "build/release")
    parser.add_argument("--mode", choices=("fifo", "immediate"), default="fifo")
    parser.add_argument("--samples", type=int, default=5)
    parser.add_argument("examples", nargs="*", default=EXAMPLES)
    args = parser.parse_args()
    if args.samples < 1:
        parser.error("--samples must be positive")

    writer = csv.writer(sys.stdout)
    writer.writerow(("Example", "Mode", "Pixels", "Frames", "FPS"))
    for name in args.examples:
        exe = args.build.resolve() / f"{name}_demo"
        try:
            pixels, fps = measure(exe, args.mode, args.samples)
        except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
            parser.exit(1, f"{error}\n")
        writer.writerow((name, args.mode, pixels, 60 * args.samples, f"{fps:.2f}"))
        sys.stdout.flush()


if __name__ == "__main__":
    main()
