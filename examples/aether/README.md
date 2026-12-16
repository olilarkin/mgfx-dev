# Aether

A 150-second choreography of 2,097,152 particles in ten scenes (origin, galaxy,
iris, ocean, whale, flock, metropolis, mercury, heart, resonance) with an
original score synthesized in code.

**Credit:** Aether was created by **Ivan Fioravanti** as a native macOS app in
Swift, AppKit and Metal: <https://github.com/ivanfioravanti/aether>. This
example is a port of that work to MGFX. The choreography, shaders, score and
interface design are his; the port translates the Metal shaders to WGSL, the
renderer to WebGPU, the overlay to Skia and the score synthesizer to an
in-process C++ function.

## Run

```bash
make release
./build/release/aether_demo                    # with sound (score synthesizes in ~5 s)
./build/release/aether_demo --time 54 --paused # start on the whale, paused
./build/release/aether_demo --headless --immersive --time 99 --paused --screenshot out.png --frames 3
```

Options: `--time`, `--mute`, `--paused`, `--immersive`, `--fullscreen`, plus the
standard MGFX `--width/--height/--screenshot/--video/--frames`. Screenshots and
video advance time by exactly 1/60 s per frame.

## Controls

| Input | Action |
|---|---|
| Drag | Push the particles; they settle back on release |
| Shift + drag | Pull the particles |
| Alt + drag, or right drag | Orbit the camera |
| Scroll or pinch | Zoom |
| C, double click | Reset camera and forces |
| Space | Pause or resume choreography and score |
| 0–9, Left/Right | Jump to a scene, step between scenes |
| Shift + Left/Right | Skip five seconds |
| F, M, D | Full screen, sound, stats |
| I, H | Hide controls, controls guide |
| R, Q | Restart, quit |

## Files

| File | Contents |
|---|---|
| `resources/aether.wgsl` | Scenes, transitions, particle physics, sky, bloom and tone mapping |
| `aether_renderer.*` | WebGPU passes: compute, instanced grains, atmosphere, 7-level bloom, finish |
| `aether_score.*` | The stereo score, synthesized at 48 kHz |
| `aether_timeline.h` | Scene cues and transition intervals |
| `aether_demo.*` | Transport and clock sync, input, Skia overlay |

## Differences from the original

- Interface text is in English (the original is in Italian).
- Grains are instanced quads (WebGPU has no point sizes).
- The stats panel shows frame time rather than Metal GPU time.
- The original's `--test`, `--smoke`, `--bench` and scripted interaction video are not ported.
