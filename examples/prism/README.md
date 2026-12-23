# Prism / 145

**Contains pulsing light and rapid flashes.** Space pauses and resumes the audio clock. Escape closes the window. Playback ends after 435 beats.

The score is original stereo synthesis at 48 kHz. A Node render makes the same sample buffer available to the film encoder and to MGFX Web Audio. No network, MIDI device or additional media is needed to play the packaged EXE.

- `clock.js` defines tempo, gates, drum rests and swells.
- `score.mjs` renders oscillators, filters, percussion, delay and reverb to Prism.wav.
- `sculpture.js` draws a 192 × 36 grid of instanced cubes in Three.js. The vertex shader maps the grid onto eight surfaces. A second pass integrates several mip levels for bloom.
- `main.js` samples AudioContext.currentTime every frame. Slow frames skip ahead to the current musical position.
- `film.js` advances the same scene by exactly 145/1800 beats per frame for 5,400 frames.

## Windows export

Use PowerShell from the MGFX root with Node 24, FFmpeg and Three.js r180 installed in examples/three_js. Run `npm ci --prefix examples/three_js` if needed.

Build the [MGFX CLI](../../tools/cli/README.md) with `MGFX_ENABLE_WEBGL=ON` and `MGFX_ENABLE_LABSOUND=ON`. The export script uses `build/cli/mgfx.exe` by default.

```powershell
./examples/prism/export.ps1
```

Pass `-Cli path/to/mgfx.exe` to select another compatible CLI. Use `-SkipFilm` for executable only. The default destination is build/PrismOutput. The export replaces same-named outputs and stages the scripts, Three.js modules, license and audio there under source.
