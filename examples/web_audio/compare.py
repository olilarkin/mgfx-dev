"""Check both mono WAVs from phrase.js and summarize repeated probe timings."""
import math
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import wave

RATE = 48000


def verify(path):
    with wave.open(str(path)) as f:
        if (f.getframerate(), f.getnchannels(), f.getsampwidth(), f.getnframes()) != (RATE, 1, 2, 96000):
            raise ValueError(f"{path}: wrong WAV format")
        pcm = struct.unpack("<96000h", f.readframes(96000))
    if any(pcm[:4800]) or any(pcm[88810:]):
        raise ValueError(f"{path}: expected silent lead-in and tail")
    for i, target in enumerate([440, 554.365, 659.255, 880]):
        start = 4800 + i * 21600
        plateau = pcm[start + 1920:start + 10560]
        crossings = [n for n in range(1, len(plateau)) if plateau[n - 1] <= 0 < plateau[n]]
        if len(crossings) < 2:
            raise ValueError(f"{path}: no tone at note {i}")
        pitch = RATE * (len(crossings) - 1) / (crossings[-1] - crossings[0])
        if abs(pitch - target) > 0.3:
            raise ValueError(f"{path}: note {i} expected {target} Hz, got {pitch}")
        for offset, level in [(0, .045), (1440, .18), (14400, .106), (20160, 0)]:
            p = start + offset
            peak = max(map(abs, pcm[p:p+240])) / 32768
            if abs(peak - level) > .008:
                raise ValueError(f"{path}: wrong envelope at {p}: {peak}")
    return pcm


def measure(name):
    exe = Path("wa_" + name + (".exe" if sys.platform == "win32" else "")).resolve()
    times = []
    for _ in range(7):
        output = subprocess.check_output([exe, "phrase.js", name + ".wav"], text=True)
        stats = dict(pair.split("=") for pair in output.splitlines()[-1].split())
        times.append([float(stats[key]) for key in ("median_us", "p99_us")])
    med, p99 = map(statistics.median, zip(*times))
    print(f"{name}: {exe.stat().st_size} bytes, median {med:g} us, p99 {p99:g} us")
    subprocess.run([exe, "chord.js", name + "-chord.wav"], check=True, stdout=subprocess.PIPE)
    with wave.open(name + "-chord.wav") as f:
        samples = struct.unpack("<96000h", f.readframes(96000))
    # Two sine waves start at zero on frame 6576 and stop before frame 38928.
    if (any(samples[:6576]) or not samples[6577] or
            not samples[38927] or any(samples[38928:])):
        raise ValueError(f"{name}: oscillator start/stop mismatch")
    return verify(name + ".wav")


if __name__ == "__main__":
    lab, rust = measure("lab"), measure("rust")
    diff = [abs(a - b) for a, b in zip(lab, rust)]
    print(f"Maximum difference {max(diff)} PCM16 units, RMS {math.sqrt(statistics.mean(d*d for d in diff))/32768:.6g}")
    if max(diff) > 2:
        raise ValueError("The engine outputs differ by more than two PCM16 units")
