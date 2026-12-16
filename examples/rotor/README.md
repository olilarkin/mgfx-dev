# ROTOR

A 235-second procedural interpretation of Autechre’s *Gantz Graf*. The pictured machine
is built from projected metal panels. The synthesizer renders stereo at 48 kHz on
startup, then the audio playback position drives the moving parts. No media files
or external tools are needed for playback.

Build a native configuration with Graphite and MGFX_ENABLE_PLAYER enabled.

```sh
cmake --build build/release --target rotor_demo
./build/release/rotor_demo
```

Space pauses and resumes, F toggles fullscreen and Escape exits. Use
`--offset 60000` to start one minute in. Positive `--visual-delay` values
delay the live picture by the specified number of milliseconds.

## Score

The supplied video was silent. The matching audio track provided timing and
spectral cues for gestures.inc. Each 40 ms cue encodes the strongest low
frequency bin and five 4-bit intensity levels. These control the oscillators,
FM, gated noise, piston displacement, blade extension and camera movement.
The sounds and geometry are approximate reconstructions.

To regenerate the cues from a local recording, run these commands from the
repository root. The analyzer pads or truncates to 235 seconds. Rebuild after
changing the score.

```sh
ffmpeg -i input.webm -ac 1 -ar 12000 -f f32le build/analysis.f32
node examples/rotor/analyze.cjs build/analysis.f32 > examples/rotor/gestures.inc
```

## Offline export

Video uses a fixed frame clock. Use the same offset for both passes.

```sh
./build/release/rotor_demo --pcm build/rotor.f32
./build/release/rotor_demo --headless --video build/rotor-picture.mp4 --fps 30 --frames 7050
ffmpeg -i build/rotor-picture.mp4 -f f32le -ar 48000 -ac 2 -i build/rotor.f32 -c:v copy -c:a aac -b:a 256k build/rotor-full.mp4
```
