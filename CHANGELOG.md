# Changelog

## Unreleased

### Added

- `NOTICE.txt`, with the licenses of the third-party code and data behind `ResonanceAudio`. The CLI downloads include it. Ship it with apps made by `mgfx compile`.

## 0.0.5 (2026-12-28)

### Added

- `ResonanceAudio` in scripts: binaural spatial audio for headphones with room reflections and reverb, with the API of Google's resonance-audio web SDK. It needs a build with LabSound, such as the CLI, and is not available in browsers yet.

### Changed

- Native Web Audio follows the specification and browsers more closely. Square and sawtooth oscillators are band-limited and 1.5 dB quieter, as in Chrome, and changes to parameters such as gain are no longer smoothed.

## 0.0.4 (2026-12-27)

### Added

- `mgfx run --live` reloads JavaScript and TypeScript edits in the open window. `mgfx.param()` values survive a reload, `mgfx.state()` keeps simulation data, and a broken edit leaves the previous sketch running.
- `MGFXSwiftUI`, a Swift package that embeds JavaScript sketches in SwiftUI apps on macOS, iOS and visionOS.
- Gaussian splatting from C++ and JavaScript, with 3DGS PLY, `.splat` and procedural data, sorted on the CPU or the GPU.
- Tilt and motion of the device: `devicemotion` and `deviceorientation` events in scripts, and `mgfx::motion` in C++.
- WebGPU error scopes, `GPUShaderModule.getCompilationInfo()`, 3D render slices and optional texture features in scripts.
- Experimental support for p5.js 2.4.

### Changed

- Each WebGL canvas in a script has its own context and drawing buffer, and each WebGPU canvas its own context and textures.
- Better compatibility with Three.js r188, including `three/webgpu` and `three/tsl` imports and per-target blending and write masks.
