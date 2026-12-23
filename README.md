# MGFX

MGFX is a C++20 graphics framework for audio visual artworks, sketches,
games and ambitious audio plugin interfaces on macOS, Windows and Linux.
It uses SDL3 for windows and input, Skia Graphite for 2D drawing, 
and WebGPU for 3D graphics and compute.

You can also write JavaScript and TypeScript sketches and package them as
native apps with the [MGFX CLI](tools/cli/README.md), including support for 
three.js and p5.js.

[Run a sketch](#javascript-cli) · [Build a C++ app](#cmake-integration) · [Embed a plugin editor](Documentation/README.md#plugin-integration) · [Agent skills](#skills-for-coding-agents) · [Guides](#guides)

## Building

Install Git, a C++20 compiler, CMake 3.25+ and Ninja. The macOS and Linux
commands also use Make. The first build downloads Skia and Dawn.

```sh
git clone --recurse-submodules https://github.com/iPlug3/mgfx.git
cd mgfx
```

Choose a target below, or skip to [CMake integration](#cmake-integration)
to build MGFX as part of your app.

| Target | macOS and Linux | Windows | Output |
| --- | --- | --- | --- |
| JavaScript CLI | `make cli` | [CMake commands](tools/cli/README.md) | `build/cli/mgfx` (`mgfx.exe` on Windows) |
| C++ library | `make release` | `.\build.bat release` | `build/release/` |

## Usage

### JavaScript CLI

From the repository root, create a sketch and run it with live reload.

```sh
build/cli/mgfx init my-sketch
build/cli/mgfx run my-sketch/sketch.js --watch
```

Edit `my-sketch/sketch.js` and save to see your changes. Press **Esc** to quit.
To [package the sketch](tools/cli/README.md#package) as a native executable, run
`build/cli/mgfx compile my-sketch/sketch.js -o my-sketch/app`.

### CMake integration

Put the `mgfx` folder and the [sample main.cpp](Documentation/README.md#quick-example)
in your project directory. Save this as `CMakeLists.txt` in the same directory.

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES C CXX)

set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(mgfx)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE mgfx)
```

Build the app from your project directory.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target my_app
```

## Skills for coding agents

Use [`mgfx-cli`](.claude/skills/mgfx-cli) for sketches and `mgfx-framework`
for C++ apps and plugins. Install either plugin or both.

If you're working in this repository, the [skills](.claude/skills) are already
available to Claude Code. Other agents can use the `.agents/skills` symlink.
On Windows, Git creates the link only when `core.symlinks` is enabled.

### Claude Code

```
/plugin marketplace add iPlug3/mgfx
/plugin install mgfx-cli@mgfx
/plugin install mgfx-framework@mgfx
```

### Codex

```sh
codex plugin marketplace add iPlug3/mgfx
codex plugin add mgfx-cli@mgfx
codex plugin add mgfx-framework@mgfx
```

### Cursor, Gemini CLI and other agents

Use the [skills installer](https://github.com/vercel-labs/skills) with Node.js.

```sh
npx skills add iPlug3/mgfx                    # choose skills and agents
npx skills add iPlug3/mgfx --skill mgfx-cli   # only the CLI skill
```

## Guides

- **C++** · [Framework overview](Documentation/README.md#features) · [Build options](Documentation/README.md#build-options) · [Plugin integration](Documentation/README.md#plugin-integration)
- **Scripting** · [TypeScript setup](tools/cli/README.md#typescript-and-javascript-editors) · [API declarations](types/mgfx.d.ts) · [Rendering without a display](tools/cli/README.md#render-canvas2d-without-a-display) · [Automation](tools/cli/README.md#automation)
- **Audio and video** · [MIDI and Ableton Link](Documentation/midi-and-link.md) · [Movie playback](Documentation/video.md)
- **Distribution** · [Screen savers](tools/cli/README.md#screen-savers) · [Screen saver template](tools/cli/screensaver/README.md) · [Windows apps](Documentation/README.md#distributing-a-windows-app)

## License

MGFX is licensed under the [GNU Affero General Public License, version 3](LICENSE)
(AGPL-3.0). Third-party code and assets keep their own licenses.
