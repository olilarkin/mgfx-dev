# Mycelium for macOS

This is a stand-alone screen saver port of MGFX's TypeScript Mycelium example
from examples/typescript/mycelium at bc6f93d. It uses Apple JavaScriptCore.
The five scenes run for 18 seconds each. The score still generates waves
without opening an audio device. There are no interactive controls or overlays.

## Install

[Build the saver](#edit-and-build) first. The resulting `dist/Mycelium.saver`
is ad hoc signed for local development and has not been notarized.
Close the preview and run `./Install.command` from your unlocked desktop.
It backs up the previous Mycelium bundle under ~/Library and asks only your
legacyScreenSaver processes with this saver loaded to quit. macOS starts fresh
hosts on demand. Select Mycelium in System Settings. If they remain cached,
log out and back in. Run ./Install.command --check to compare loaded inodes
with the installed executable. You can also copy the bundle into
~/Library/Screen Savers/ manually and log out and back in.
It has its own identifier and view class, so MGFX Sketch can stay installed.

## Rendering

- WebGPU uses the original WGSL kernels and 2,097,152 agents, reduced to
  262,144 agents for small system previews. The host requests 60 fps full
  screen and 30 fps in previews.
- When hardware initialization fails, a parallel native CPU simulation runs
  live. It shares the scene presets, glyph layout and score through JavaScriptCore.
  It uses about 468,000 agents at full size, a smaller field, simplified lighting
  and a shorter bloom filter. Resizing the CPU view reseeds it.

## Edit and build

Change the word in sketch/scenes.ts (short Latin letters work best), or edit
sceneSeconds in sketch/main.ts. With esbuild on PATH, run ./package.sh to
rebundle the TypeScript and sign the result. The script reuses the executable
in dist/Mycelium.saver unless build/Mycelium exists. Keep a copy of the
original bundle. Optional arguments gpu and raster force a specific backend.
Reinstall the updated bundle after packaging.

For the first build and native changes, use Xcode, Python 3, Ninja and
esbuild. Initialize the MGFX submodules and run `make cli` from the repository
root. Then run these commands from `examples/screensaver/mycelium`.
The last test requires Node.js.

```sh
python3 src/build.py ../../../build/cli
./package.sh
./test.sh
node tests/sequence.cjs
```

The AppKit test compares changing frames, resize and restart in both view sizes.
The Node test checks commands and scene changes over 91 seconds of simulated
time with a mock GPU. The CPU path was tested in AppKit, including a shortened
scene cycle. The test machine exposed no hardware GPU to the build process.
To check actual WebGPU drawing on a Metal Mac, run ./package.sh gpu and
./test.sh, then restore automatic selection with ./package.sh.

## 1.1 • Full-screen recovery

The native host now calls the GPU draw function directly each frame. It checks
GPU queue completion, limits outstanding submissions to two frames and switches
to a fresh CPU colony after a GPU error or two seconds without simulation
progress in automatic mode. A full-screen view that is still active but has
received no host callbacks for half a second uses a backup timer until normal
callbacks return. stopAnimation cancels that timer. This cannot recover a
blocked main thread or a suspended macOS process.

To simulate a host callback gap and check for changing pixels over a complete
scene cycle, run these from the project directory with Xcode installed.

```sh
mkdir -p build
xcrun clang -fobjc-arc tests/HostGap.m -framework AppKit -framework ScreenSaver -o build/gap
build/gap "$PWD/dist/Mycelium.saver"
xcrun clang -fobjc-arc tests/Soak.m -framework AppKit -framework ScreenSaver -framework QuartzCore -o build/soak
build/soak "$PWD/dist/Mycelium.saver" 100
```

## 1.2 • Diagnosing a freeze

The 1.0 host waits for a requestAnimationFrame callback. The 1.1 script
expects a direct call from the native host. A cached 1.0 binary can load a
new script. Version 1.2 supports both clocks, bypasses the unused Skia render
pass on WebGPU and opts out of SDL's automatic display sleep assertion.
Refresh both hosts to get the native changes.

After a freeze, run this in Terminal on the Mac.

```sh
/usr/bin/log show --last 15m --style compact --predicate 'eventMessage CONTAINS "Mycelium 1.2"'
```

A background timer logs start, stop, 15-second summaries and main-thread
gaps of two seconds or more. A gap at idle means no render call is running.
A gap at acquire, js-draw, finish-frame or present narrows down where the
GPU frame stopped. Host and backup count incoming ticks. Frames counts
completed render attempts, including skipped frames. gpuDone counts successful
queue completions, which do not guarantee visible presentation. No timer
can log while the entire process is suspended.

To test a blocked main thread in isolation, compile and run the watchdog test.

```sh
mkdir -p build
xcrun clang++ -std=c++20 -fobjc-arc tests/Watch.mm -framework AppKit -framework QuartzCore -o build/watch
build/watch
```
