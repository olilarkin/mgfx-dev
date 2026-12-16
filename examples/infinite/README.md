# Infinite

A red sphere traces a Penrose triangle. Each time it returns to the top,
the triangle inside has grown to take its place. The continuous tone rises
an octave in the same eight seconds. Twelve glass notes divide the lap,
with a stronger strike at each corner and a reflection in the opposite ear.

The SkSL shader builds each beam from distances to three edges. A face on
the outside of one beam becomes the inside of its neighbour. The soundtrack
uses two Shepard scales, one sliding and one stepped. Octave-spaced voices
fade in at the bottom of the range and out at the top. The tilt and volume
swell complete a slower cycle over four laps.

## Run

Use a native release build with Graphite and MGFX_ENABLE_PLAYER enabled.

```sh
cmake --build build/release --target infinite_demo
./build/release/infinite_demo
```

**Space** pauses or resumes, **F** toggles fullscreen and **Esc** exits.
The picture follows the audio player during live playback.

## Export a 32-second cycle

With FFmpeg on PATH, run these commands from the release directory.
Offline frames use the capture frame rate as their clock.

```sh
./infinite_demo --headless --video picture.mp4 --fps 60 --frames 1920
./infinite_demo --pcm sound.f32
ffmpeg -i picture.mp4 -f f32le -ar 48000 -ac 2 -i sound.f32 -c:v copy -c:a aac -b:a 256k Infinite.mp4
```
