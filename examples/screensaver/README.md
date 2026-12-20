# A JavaScript screen saver for macOS and Windows

From the repository root with submodules initialized, run `make screensaver`.
The [example](sketch/main.js) draws animated ribbons. Both platforms link MGFX
statically and run the sketch in the saver process. Building and testing leave
your system screen saver settings unchanged.

Screen savers skip ImGui render callbacks and the parameter panel. The
`make screensaver` target also omits ImGui from the standalone build.

The [CLI packager](../../cli/README.md#screen-savers) exports JavaScript and
TypeScript sketches without rebuilding the host. Run
`mgfx compile examples/screensaver/sketch/main.js --screensaver -o Ribbons`
for `Ribbons.saver` on macOS or `Ribbons.scr` on Windows. On Linux the
CLI writes an XScreenSaver-style executable, `Ribbons`; this CMake template
doesn't build Linux savers.

## Windows

Use an x64 Visual Studio developer shell with Ninja and LLVM on PATH. If you
don't have GNU Make, build directly with CMake from the repository root.

```powershell
cmake -B build/screensaver -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DMGFX_STATIC=ON -DMGFX_BUILD_EXAMPLES=OFF -DMGFX_BUILD_SCREENSAVER=ON -DMGFX_ENABLE_IMGUI=OFF
cmake --build build/screensaver --target screensaver
& ".\build\screensaver\MGFX Sketch.scr" /s
```

The QuickJS host spans the virtual desktop. Press a key, click or move the
mouse to exit. Windows uses `/p HWND` for the embedded preview and `/c` for
settings. The example has no runtime options.

To install, copy **MGFX Sketch.scr** to a permanent folder, right-click it
and choose **Install**. The default build needs only this file. It embeds
the sketch and ICU text data as Windows resources and reads both from memory.
Sketches with additional assets unpack their files to a private temporary
directory for relative file access and remove it on normal exit. Optional
[WebGL and video builds](../../Documentation/README.md#distributing-a-windows-app)
can require extra DLLs. Only use sketches and assets you trust.

## macOS

The Make target builds **build/screensaver/MGFX Sketch.saver** with JavaScriptCore.

To try it, use Finder’s Go to Folder to open `~/Library/Screen Savers/`,
copy the bundle there and select **MGFX Sketch** in System Settings.
Packaging runs the staged sketch in an offscreen preview window and saves
one frame as `thumbnail.png` (90 × 58) and `thumbnail@2x.png` (180 × 116).
This requires a graphical macOS session and a working renderer for the chosen mode.
The build signs the bundle ad hoc for local use. Distribution requires
separate signing and notarization.

## Use your own sketch

Edit `examples/screensaver/sketch/main.js` or point CMake at a dedicated
folder with an entry file and its assets. After the initial Make build:

```sh
cmake -S . -B build/screensaver -DMGFX_SAVER_SKETCH_DIR="$HOME/Art/My Sketch"
cmake --build build/screensaver --target screensaver
```

Close any active preview, rerun the second command after edits and replace
the installed files. The target stages a fresh copy each time, so deleted
assets disappear. It excludes hidden files and node_modules and rejects
symlinks. Only package trusted code and files intended for distribution.

- **JavaScript** works directly for a standalone main.js. Use
  `requestAnimationFrame` and read canvas.width and canvas.height each frame.
- **TypeScript and imports** use esbuild at packaging time. Put esbuild on
  PATH or set `MGFX_ESBUILD` to the executable. main.ts takes
  precedence. Set `MGFX_SAVER_BUNDLE=1` in the build environment to force
  bundling of JS when automatic import detection misses a module. Wrap
  top-level await in an async function. Assets resolve from the sketch folder.
- **p5.js 1.x** uses global-mode main.js and a local p5.min.js. For p5-sound
  also supply p5.sound.js and configure `-DMGFX_ENABLE_LABSOUND=ON`.

## Rendering

Set `-DMGFX_SAVER_MODE=auto`, `gpu`, `raster`, `p5` or `p5-sound` when configuring.
The default auto mode embeds MGFX in a ScreenSaverView or HWND. If a GPU surface is
unavailable it restarts the script on Skia raster. GPU-only sketches need
their own fallback or strict gpu mode. The p5 modes require GPU support.
The usual MGFX feature switches apply, for example `make screensaver WEBGL=1`.

Each view owns its JS state. The target is 60 fps full-screen and 30 fps in
previews. On macOS an active full-screen view supplies backup ticks if host callbacks
stop. The raster backend restarts on resize and caps rendering at about two
megapixels. For independent full-frame drawings such as runtime shaders,
add a line containing only `// MGFXSaver: independent-frames` to the entry
file to opt into parallel CPU drawing. This requires redrawing the entire
frame without reading pixels or relying on preserved canvas state.

Keep sketches autonomous. macOS can dismiss the saver on input and restrict
filesystem or device access. Look for MGFXSaver in macOS Console or the
Windows debugger output.

## Test the saver

The smoke test expects a moving sketch. On Windows it copies just the `.scr`
into an empty directory, runs it there and opens a small preview
twice on an interactive desktop, checks for changing pixels before and after
resize, and verifies that the process exits when the parent closes. On macOS
it checks preview and regular frames, resize, stop and restart in AppKit.
Raster mode on macOS also exercises recovery from missing host callbacks.

```sh
make screensaver SCREENSAVER_ARGS="-DMGFX_BUILD_TESTS=ON -DMGFX_SAVER_MODE=raster"
cmake --build build/screensaver --target screensaver_test
ctest --test-dir build/screensaver -R screensaver --output-on-failure
```

To test GPU drawing, repeat with `-DMGFX_SAVER_MODE=gpu`.
The mode and sketch directory persist in the CMake cache. Restore auto mode
with `cmake -B build/screensaver -DMGFX_SAVER_MODE=auto` and rebuild.
