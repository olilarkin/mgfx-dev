# A JavaScript screen saver for macOS

From the repository root with submodules initialized, run `make screensaver`.
This builds **build/screensaver/MGFX Sketch.saver** with JavaScriptCore and
a statically linked MGFX. The [example](sketch/main.js) draws animated ribbons.
The saver runs in the macOS host without a separate CLI process.

To try it, use Finder’s Go to Folder to open `~/Library/Screen Savers/`,
copy the bundle there and select **MGFX Sketch** in System Settings.
Packaging runs the staged sketch in an offscreen preview window and saves
one frame as `thumbnail.png` (90 × 58) and `thumbnail@2x.png` (180 × 116).
This requires a graphical macOS session and a working renderer for the chosen mode.
The build signs the bundle ad hoc for local use. Distribution requires
separate signing and notarization. Building and testing do not install it.

## Use your own sketch

Edit `examples/screensaver/sketch/main.js` or point CMake at a dedicated
folder with an entry file and its assets. After the initial Make build:

```sh
cmake -S . -B build/screensaver -DMGFX_SAVER_SKETCH_DIR="$HOME/Art/My Sketch"
cmake --build build/screensaver --target screensaver
```

Rerun the second command after edits, close any active preview and replace
the installed bundle. The target stages a fresh copy each time, so deleted
assets disappear. It excludes hidden files and node_modules and rejects
symlinks. Only package trusted code and files intended for distribution.

- **JavaScript** works directly for a standalone main.js. Use
  `requestAnimationFrame` and read canvas.width and canvas.height each frame.
- **TypeScript and imports** use esbuild at packaging time. Install it with
  `brew install esbuild` or set `MGFX_ESBUILD` to the executable. main.ts takes
  precedence. Set `MGFX_SAVER_BUNDLE=1` in the build environment to force
  bundling of JS when automatic import detection misses a module. Wrap
  top-level await in an async function. Assets resolve from the sketch folder.
- **p5.js 1.x** uses global-mode main.js and a local p5.min.js. For p5-sound
  also supply p5.sound.js and configure `-DMGFX_ENABLE_LABSOUND=ON`.

## Rendering

Set `-DMGFX_SAVER_MODE=auto`, `gpu`, `raster`, `p5` or `p5-sound` when configuring.
The default auto mode embeds MGFX in a ScreenSaverView. If a GPU surface is
unavailable it restarts the script on Skia raster. GPU-only sketches need
their own fallback or strict gpu mode. The p5 modes require GPU support.
The usual MGFX feature switches apply, for example `make screensaver WEBGL=1`.

Each view owns its JS state. The target is 60 fps full-screen and 30 fps in
previews. An active full-screen view supplies backup ticks if host callbacks
stop. The raster backend restarts on resize and caps rendering at about two
megapixels. For independent full-frame drawings such as runtime shaders,
add a line containing only `// MGFXSaver: independent-frames` to the entry
file to opt into parallel CPU drawing. This requires redrawing the entire
frame without reading pixels or relying on preserved canvas state.

Keep sketches autonomous. macOS can dismiss the saver on input and restrict
filesystem or device access. Errors appear under MGFXSaver in Console.

## Test the bundle

The smoke test expects a moving sketch. It loads the bundle in an AppKit
process, checks preview and regular frames, resizes, stops and restarts.
Raster mode also exercises recovery from missing host callbacks.

```sh
make screensaver SCREENSAVER_ARGS="-DMGFX_BUILD_TESTS=ON -DMGFX_SAVER_MODE=raster"
cmake --build build/screensaver --target screensaver_test
ctest --test-dir build/screensaver -R '^screensaver$' --output-on-failure
```

To test GPU drawing on a Metal Mac, repeat with `-DMGFX_SAVER_MODE=gpu`.
The mode and sketch directory persist in the CMake cache. Restore auto mode
with `cmake -B build/screensaver -DMGFX_SAVER_MODE=auto` and rebuild.
