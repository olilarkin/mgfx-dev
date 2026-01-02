# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Configure (from project root)
cmake -B build

# Build
cmake --build build

# Run the example
./build/hello-sdl3webgpu
```

## Architecture

This is a WebGPU graphics project using SDL3 for window management, based on the [Learn WebGPU for C++](https://eliemichel.github.io/LearnWebGPU) tutorial series.

**Key components:**
- **main.cpp** - Entry point with SDL3 window creation and WebGPU surface initialization
- **modules/sdl3webgpu** - Extension providing `SDL_GetWGPUSurface()` to bridge SDL3 windows with WebGPU surfaces
- **utils.cmake** - CMake utility function `target_treat_all_warnings_as_errors()`

**Dependencies (fetched via CMake FetchContent):**
- SDL3 (release-3.2.8) - Window/event handling
- WebGPU-distribution (wgpu-native or Dawn) - WebGPU implementation

**Build treats all warnings as errors** with `-Wall -Wextra -pedantic` (GCC/Clang) or `/W4` (MSVC).
