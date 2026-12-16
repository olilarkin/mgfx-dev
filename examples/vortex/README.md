# Vortex

A 32-second loop of monochrome op art and synthesized stereo sound.
The moving, high-contrast patterns may be uncomfortable for sensitive viewers.

Build with Graphite and the MGFX audio player enabled in a native release build.

```sh
cmake --build build/release --target vortex_demo
./build/release/vortex_demo
```

**Space** pauses or resumes, **F** toggles fullscreen and **Esc** exits.
Try `--offset 16000` to jump to the counter-rotating checkerboard.

The 120 BPM score drives a pair of logarithmic spirals. Kick drums twist the
center, bass changes the ribbon width, and hi-hats widen the fine lines.
The strongest bell on each side drives a traveling ripple, with pitch setting
its height. Echoes and note tails wrap around the end of the score.

Live rendering follows the audio player's position. If the audio device adds
latency, `--visual-delay 25` delays the picture by 25 ms. Negative values
advance it. Offline rendering uses the frame index instead.

## Capture

With FFmpeg on PATH, run these commands from the build directory to export
one cycle. If using `--offset`, give both invocations the same value.

```sh
./vortex_demo --headless --video picture.mp4 --fps 60 --frames 1920
./vortex_demo --pcm sound.f32
ffmpeg -i picture.mp4 -f f32le -ar 48000 -ac 2 -i sound.f32 -c:v copy -c:a aac -b:a 256k Vortex.mp4
```
