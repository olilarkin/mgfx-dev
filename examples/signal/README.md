# SIGNAL

Four 48-second studies for stereo sound and a dark screen. Aperture and Parallax
use rapid, high-contrast patterns. Start at a moderate listening level.

| Key | Start | Study | Sound and image |
| --- | --- | --- | --- |
| 1 | 0 s | Aperture | Dry clicks displace horizontal slices of a monochrome test signal. |
| 2 | 48 s | Diode | Three bands of light cross a dot matrix. Pitch locates the bright accents. |
| 3 | 96 s | Parallax | Bell pairs invert rings of a warped op-art print. |
| 4 | 144 s | Crystal | A 17 × 17 × 17 lattice folds into a shell, a torus and twin clouds over FM bass. |

## Play

Build the native target with Graphite and the MGFX audio player enabled.
From the repository root with a configured release build, run

```sh
cmake --build build/release --target signal_demo
./build/release/signal_demo
```

The whole program loops. Press **1–4** to jump, **Space** to hold or resume,
**F** for fullscreen, and **Esc** to exit. Use `--piece 3` to loop Parallax alone.
In single-piece mode the number keys select a new solo loop.
Use `--offset 6000` to start six seconds into the selected program.

Each study has six eight-second sections. The opening introduces a motif,
then the bass enters and the melody shifts against the beat. At 24 seconds
the drums pull back. The busiest variation arrives at 32 seconds, followed by
a reversed pitch sequence and a sparse ending. To hear the transition into
the breakdown, try `--piece 3 --offset 22000`.

## Timing and capture

`score.cpp` sequences notes on a 120 BPM grid and renders stereo samples
before playback. The audio and visuals use the same integer sample offsets,
including separate events for the two panned echoes. Each active note has a
visual envelope. Short clicks leave a slightly longer mark to stay visible
between frames. Stereo pan places accents horizontally and pitch determines
their height. The strongest events also drive the overall shape.

Live frames follow the MGFX audio player's position. Output hardware can add
latency. If the image arrives early, try `--visual-delay 25` to hold it back
25 ms. Negative values advance the image. This only affects live playback.

Screenshot and video modes use frame number divided by frame rate instead,
so rendering can run faster or slower than playback.

With FFmpeg on PATH, export a full cycle from the release directory using

```sh
./signal_demo --headless --video picture.mp4 --fps 60 --frames 11520
./signal_demo --pcm sound.f32
ffmpeg -i picture.mp4 -f f32le -ar 44100 -ac 2 -i sound.f32 -c:v copy -c:a aac -b:a 256k SIGNAL.mp4
```

For one study use the same `--piece` on both invocations and 2880 frames.
PCM export always starts at the beginning of the selected program.
