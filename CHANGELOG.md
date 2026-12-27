# Changelog

## Unreleased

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
