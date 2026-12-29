# MGFX

MGFX is a C++20 graphics framework for audio visual artworks, sketches,
games and ambitious audio plugin interfaces on macOS, Windows and Linux.
It uses SDL3 for windows and input, Skia Graphite for 2D drawing, 
and WebGPU for 3D graphics and compute.

You can also write JavaScript and TypeScript sketches and package them as
native apps with the [MGFX CLI](tools/cli/README.md), including support for 
three.js and p5.js.

[Install the CLI](#install-the-cli) · [Run a sketch](#javascript-cli) · [Use SwiftUI](#swiftui) · [Build a C++ app](#cmake-integration) · [Embed a plugin editor](docs/README.md#plugin-integration) · [Agent skills](#skills-for-coding-agents) · [Guides](#guides)

## Install the CLI

To write sketches you only need the `mgfx` command, not this repository.

On a Mac with Apple silicon and macOS 26 or later, install it with
[Homebrew](https://brew.sh).

```sh
brew install olilarkin/tap/mgfx
```

On other systems, [build it from source](#building). Then [run a sketch](#javascript-cli).

## Building

You need this to build C++ apps, or the CLI from source.

Install Git, a C++20 compiler, CMake 3.25+ and Ninja. The macOS and Linux
commands also use Make. The first build downloads Skia and Dawn.

```sh
git clone --recurse-submodules https://github.com/olilarkin/mgfx.git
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

Create a sketch and run it with live reload. If you built the CLI yourself,
use `build/cli/mgfx` in place of `mgfx`.

```sh
mgfx init my-sketch
mgfx run my-sketch/sketch.js --live
```

Edit `my-sketch/sketch.js` and save to see your changes. [Live reload](tools/cli/README.md#live-reload)
keeps slider values and data registered with `mgfx.state()`. Use `--watch` for
a fresh start on each entry file edit. Press **Esc** to quit.
To [package the sketch](tools/cli/README.md#package) as a native executable, run
`mgfx compile my-sketch/sketch.js -o my-sketch/app`.

### SwiftUI

Add the MGFX repository root as a Swift package in Xcode and link
`MGFXSwiftUI`. The package downloads a prebuilt XCFramework for macOS,
iOS and visionOS.

```swift
import MGFXSwiftUI

// Inside a SwiftUI view, with a local JavaScript module URL
MGFXView(scriptURL: url)
```

See the [SwiftUI guide](swift/README.md) for inline scripts, pause and
reload controls, error handling and local builds.

### CMake integration

Create a repository for your app and add MGFX as a submodule. The second
`submodule` command fetches MGFX's own dependencies.

```sh
git init my_app
cd my_app
git submodule add https://github.com/olilarkin/mgfx.git
git submodule update --init --recursive
```

Your repository records the MGFX commit it uses. Clone your app elsewhere with
`git clone --recurse-submodules`.

Next to the `mgfx` folder, add the two files described below.

```
my_app/
├── CMakeLists.txt
├── main.cpp
└── mgfx/
```

1. Copy the [quick example](docs/README.md#quick-example) into `main.cpp`.
2. Save this as `CMakeLists.txt`. Use the one in `my_app`, and leave
   `mgfx/CMakeLists.txt` unchanged.

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES C CXX)

# On Windows, link MGFX into the app and use the same MSVC runtime
if(WIN32)
  set(MGFX_STATIC ON CACHE BOOL "")
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(mgfx)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE mgfx)
```

Build from `my_app`. On Windows, use the **x64 Native Tools Command Prompt
for VS**. The first configure downloads Skia and Dawn.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target my_app
```

Run `./build/my_app` on macOS and Linux or `build\my_app.exe` on Windows.
A window opens with the text "Hello, MGFX!".

#### Using FetchContent instead

CMake can download MGFX for you. Skip the submodule commands and replace the
`MGFX_BUILD_EXAMPLES` and `add_subdirectory(mgfx)` lines with this. Set `GIT_TAG`
to the [release](https://github.com/olilarkin/mgfx/tags) you want, and any
[build options](docs/README.md#build-options) before `FetchContent_MakeAvailable`.

```cmake
include(FetchContent)
FetchContent_Declare(mgfx
  GIT_REPOSITORY https://github.com/olilarkin/mgfx.git
  GIT_TAG v0.0.1)
set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "")
FetchContent_MakeAvailable(mgfx)
```

The source goes in `build/_deps/mgfx-src`. Each new build folder downloads
MGFX, Skia and Dawn again unless you set `FETCHCONTENT_BASE_DIR` to a shared
folder.

## Skills for coding agents

Use [`mgfx-cli`](.claude/skills/mgfx-cli) for sketches and `mgfx-framework`
for C++ apps and plugins. Install either plugin or both.

If you're working in this repository, the [skills](.claude/skills) are already
available to Claude Code. Other agents can use the `.agents/skills` symlink.
On Windows, Git creates the link only when `core.symlinks` is enabled.

### Claude Code

```
/plugin marketplace add olilarkin/mgfx
/plugin install mgfx-cli@mgfx
/plugin install mgfx-framework@mgfx
```

### Codex

```sh
codex plugin marketplace add olilarkin/mgfx
codex plugin add mgfx-cli@mgfx
codex plugin add mgfx-framework@mgfx
```

### Cursor, Gemini CLI and other agents

Use the [skills installer](https://github.com/vercel-labs/skills) with Node.js.

```sh
npx skills add olilarkin/mgfx                    # choose skills and agents
npx skills add olilarkin/mgfx --skill mgfx-cli   # only the CLI skill
```

## Guides

- **C++** · [Framework overview](docs/README.md#features) · [Build options](docs/README.md#build-options) · [Plugin integration](docs/README.md#plugin-integration)
- **Scripting** · [TypeScript setup](tools/cli/README.md#typescript-and-javascript-editors) · [API declarations](types/mgfx.d.ts) · [Rendering without a display](tools/cli/README.md#render-canvas2d-without-a-display) · [Automation](tools/cli/README.md#automation)
- **Audio and video** · [MIDI and Ableton Link](docs/midi-and-link.md) · [Spatial audio](docs/spatial-audio.md) · [Movie playback](docs/video.md)
- **Distribution** · [Screen savers](tools/cli/README.md#screen-savers) · [Screen saver template](tools/cli/screensaver/README.md) · [Windows apps](docs/README.md#distributing-a-windows-app)

## License

MGFX is licensed under the [GNU Affero General Public License, version 3](LICENSE)
(AGPL-3.0). Third-party code and assets keep their own licenses.
The notices for spatial audio are in [NOTICE.txt](NOTICE.txt).
