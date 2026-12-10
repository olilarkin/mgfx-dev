# MGFX Glass Lab

An Apple app shell with a native Liquid Glass tweak pane over an embedded MGFX
canvas. The toolbar switches between **JavaScript** (default), **Oscilloscope**,
**Shader**, **Sponza**, **Particles**, **Chladni**, **SkParagraph**, and **String Synth** scenes.
No ImGui UI is created by this app.

## Run on macOS 26+

From the repository root:

```sh
./examples/swiftui_glass/script/build_and_run.sh
```

Or use the existing configured build:

```sh
cmake -S . -B build/release -DMGFX_BUILD_SWIFTUI_DEMO=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=26.0
cmake --build build/release --target swiftui_glass_demo
open build/release/examples/swiftui_glass/swiftui_glass_demo.app
```

Xcode 26+, Skia Graphite, `MGFX_ENABLE_SKPARAGRAPH=ON`, `MGFX_ENABLE_PLAYER=ON`, `MGFX_ENABLE_JS=ON`,
`MGFX_ENABLE_WEBVIEW=ON`, and `MGFX_FETCH_SPONZA=ON` are required. The app option
defaults off and is independent of `MGFX_BUILD_EXAMPLES`. For a bundle that can
be moved outside the build tree, configure a separate build with
`MGFX_STATIC=ON`; a shared build uses build-tree rpaths. The run script also
accepts `--debug`, `--logs`, `--telemetry`, and `--verify`.

## Run on an iPhone (iOS 26+)

Connect and pair the phone in Xcode, enable Developer Mode, and have an existing
Apple Development signing identity and provisioning profile covering the phone
and `org.iplug.mgfx.glasslab` (a wildcard profile works). Then run:

```sh
./examples/swiftui_glass/script/build_and_run_ios.sh
# If more than one phone is connected, pass its device name or UDID:
./examples/swiftui_glass/script/build_and_run_ios.sh "My iPhone"
```

The script builds a static arm64 app in `build/ios-swiftui`, selects an existing
matching development profile, signs, installs, and launches it with `devicectl`.
It does not create certificates or change developer-account settings. iOS uses
a compact scene menu and starts with controls hidden so the canvas is visible;
tap the sliders icon in the top navigation bar to reveal the native pane.
Monaco editing remains macOS-only. Keep the phone unlocked during installation
so the script can launch the app; otherwise open MGFX Glass Lab manually.

The current iOS Skia archive contains a constant ICU data object tagged for
macOS. The app build reassembles those identical data bytes for iOS in its build
directory, without modifying the downloaded archive or the shared cache.

## Sponza WebGPU scene

Select **Sponza** in the toolbar to explore the atrium using the WebGPU
browser's shared deferred renderer: cascaded shadows, ambient occlusion,
environment lighting, reflections with Hi-Z, temporal anti-aliasing, bloom,
and optional tiled lights. The native glass pane exposes the renderer's
lighting/effect controls and all eight G-buffer visualization modes.

- Drag the scene to look around. Click it to focus, then use **WASD** or arrow
  keys to move and **Q/E** to descend/ascend. Hold the pane's direction buttons
  for the same movement, including on touch hosts.
- Disable **Walk through** to orbit; drag to rotate, scroll/pinch to zoom.
- **Reset camera** restores the starting view. The pane's **Reset** button also
  restores lighting and effects. Pause holds the day/night cycle, fireflies,
  and walking; camera drag and effect edits remain available.
- Time of day follows the animated sun. A cycle speed of 1× advances one hour
  every ten seconds; set it to zero to hold a chosen time without pausing
  fireflies. Fireflies appear after dusk.

CMake reuses `cmake/FetchSponza.cmake` to download the pinned Khronos Sponza
asset (~53 MB) on first configuration. It copies the glTF, binary, textures,
and `LICENSE.md` into `Contents/Resources/Sponza`; the running app uses that
bundle directory, with no network or dependency-cache path. A missing or
unreadable bundled model is reported in the scene instead of substituting a
different model. Sponza remains subject to its bundled asset license.

`Bridge/SponzaScene` owns the shared `DeferredRenderingExample` and exposes a
small C++ host interface. `deferred_settings.h` is a plain value interface
importable by Swift. SwiftUI owns settings and movement state; native view
input is forwarded directly without pumping SDL events. Leaving the scene
removes callbacks before releasing GPU resources. Focus loss and app
inactivity clear held movement.

## JavaScript and transparent Monaco editor

The default scene animates a red square bouncing off the canvas edges in
`Resources/scripts/bouncing_square.js` using MGFX's actual
Canvas 2D bindings and JavaScript engine (`mgfx::JsContext`), rendered by Skia on
WebGPU. The browser does not render this canvas: it only edits the code.

The floating panel reuses `examples/monaco_editor/web/editor.html` and the
`mgfx.send` bridge. It is hosted by `mgfx::WebView` with `opaque=false`; the HTML,
Monaco editor, and gutter backgrounds are transparent over the native glass
surface and live MGFX graphics. The existing editor still works in its original
standalone demo; `?embedded=1` selects the local assets and transparent mode.

Monaco 0.50.0 (the version already used by the repository) is fetched once by
CMake with a pinned checksum and packaged with its license notices inside the
app's resources. No CDN or network is needed when running the editor. First
configuration needs network access to download the npm archive.

- Edit with **Live** enabled to apply after a short debounce.
- Turn Live off to stage edits, then use **Run**, Command-Enter, or Command-S to
  apply them. These run the in-memory draft; they do not write into the bundle
  or repository. Hiding/reopening the pane and switching scenes retain the draft
  for the lifetime of the app.
- **Reset** restores the bundled script. Valid reloads create a fresh JS context,
  so top-level constants and animation callbacks do not accumulate.
- Syntax and runtime errors appear below the editor and as Monaco markers. The
  last successful frame stays visible until a valid edit is applied.
- **Command-Option-P** pauses JavaScript animation; ordinary Space remains
  available for typing in Monaco. Other scenes retain Space to pause.

Native frame-size and backing-scale changes resize SDL's child view and MGFX's
GPU drawable. JavaScript reads the current logical dimensions through
`canvas.width` and `canvas.height`, receives a `window.addEventListener('resize',
...)` event, and redraws to the new bounds even while paused. Drawing uses the
host's explicit pixel/logical size ratio instead of SDL's cached scale.

This editor uses MGFX's macOS WebView backend. The shared UIKit scaffold displays
an explicit unavailable state for Monaco until a mobile WebView backend exists.
The responsive editor CSS follows Modern Web Guidance's flex-item sizing rules.

## Runtime SkSL shader and Monaco editor

Select **Shader** to edit the bundled `Resources/shaders/flow.sksl` in Monaco.
SkSL has its own syntax highlighting, comments, bracket matching, and source-line
compiler markers. The shader runs through `mgfx::RuntimeShader` on the native
Skia/WebGPU canvas. Monaco only edits source and uses the app's bundled assets.

- The **Preset** picker offers Flow, Plasma, Orbiting Rings, Metaballs, Aurora,
  Kaleidoscope, Voronoi Cells, Neon Tunnel, and Julia Fractal. Each preset has
  its own editable source, Live setting, and retained draft. Selecting a preset
  renders its last submitted source immediately, even with Live disabled.
- **Live** compiles after a 300 ms typing debounce. Disable it to stage a draft,
  then press **Compile**, Command-Enter, or Command-S to apply it.
- Compile errors appear in the scrollable status area and in Monaco. The last
  valid shader continues rendering. Fix the source and compile to recover.
- Sliders come from the successfully compiled shader's uniform metadata. Labels
  match the source, including vector components, integer values, arrays, and
  matrix components. Presets expose controls such as `zoom`, `petals`,
  `cellDensity`, and `hue`. Adding/removing uniforms updates the pane after a
  successful compile; staged or invalid edits keep the previous effect's controls.
- The host supplies `float2 resolution` in logical points and `float time` in
  seconds. These appear as automatic inputs when declared. **Animation speed**
  is a separate host playback control, shown only when `time` is declared.
- Declare a range and default in a trailing comment:

  ```glsl
  uniform float exposure; // @slider(0, 3, 1)
  uniform int petals; // @slider(3, 16, 7)
  ```

  Without an annotation, floats use 0…1 and integers use 0…10, both initially
  zero. Vector/array/matrix components share the annotated range and default.
  Values are retained per preset and across compatible recompiles, and clamped
  when the annotated range changes. Reset restores annotated defaults. Child
  effects still need external resources and produce a binding diagnostic.
- **Command-Option-P** pauses shader time; Space remains available for editing.
  Compilation and resize still work while paused, including Retina displays.
- **Reset** restores the selected preset's bundled shader and default sliders.
  Edits to other presets are kept. Hiding/reopening
  controls or switching scenes keeps the separate SkSL and JavaScript drafts
  for the window's lifetime. Staged text is applied only on an explicit compile
  or when Live is enabled. Edits do not write into the bundle or repository.

The shared native editor host follows Modern Web Guidance for accessible source
labels and preserves Monaco's keyboard navigation and diagnostic UI.

Verify all nine bundled presets compile, render distinct spatial detail,
animate, and respond to their reflected shape and hue uniforms. GPU readback also
checks custom scalar/vector/integer/array/matrix bindings, annotation defaults,
uniform removal, hot reload, binding errors, recovery, and backing-pixel resize:

```sh
cmake --build build/release --target swiftui_shader_smoke
./build/release/examples/swiftui_glass/swiftui_shader_smoke \
  build/release/examples/swiftui_glass/swiftui_glass_demo.app/Contents/Resources/shaders
```

## SkParagraph

Select **SkParagraph** for the standalone paragraph example's six pages: Basic
Styling, Font Families, Text Alignment, Decorations, Truncation, and Emoji.
The native Page picker selects a page; Reset returns to Basic Styling. Click
the canvas and use Left/Right arrows to cycle pages. Scroll the canvas, drag on
touch hosts, or use the Scroll slider to read longer pages. Short pages are
centered vertically; every page uses a centered column capped at 720 points.
Pause is disabled because these pages are static.

The app packages the original six fonts under `ParagraphFonts` and uses the
same `ParagraphDemo` rendering methods as the standalone example. The native
adapter caches each laid-out page, relayouts on width changes, and applies the
host's explicit logical-to-backing-pixel scale. Switching scenes releases its
recorded drawing and callbacks; the selected page is retained.

Verify all pages, bundled font decoding, scrolling, Retina resize, and scene
recreation with:

```sh
cmake --build build/release --target swiftui_paragraph_smoke
./build/release/examples/swiftui_glass/swiftui_paragraph_smoke \
  build/release/examples/swiftui_glass/swiftui_glass_demo.app/Contents/Resources/ParagraphFonts
```

## String Synth

Select **String Synth** to play the WGPU demo's 15-string GPU autoharp. Choose a
chord bar, drag across the strings to strum, or pull a string and release it to
pluck. The native **Strum chord** button plays the selected chord directly.
Mouse input and touch gestures use logical coordinates at every display scale.
On wide canvases, showing the controls reserves space beside the instrument;
narrow canvases and hidden controls use the full width.

The glass pane exposes all six scales with their original chord/mode groupings,
all six arpeggiator patterns and note divisions, tempo, sympathetic resonance,
volume, and damping. Chord selections on the canvas also update the native
picker. The Performance disclosure shows compute time, audio buffer usage,
underruns, and voice count. Audio-device failures appear in the pane.

Pause freezes string animation and the arpeggiator and mutes audio. App
inactivity also mutes output; switching scenes releases the audio device and GPU
resources. Control values are retained when returning to the scene. Reset
restores C Major and the default controls.

Verify scale/chord rendering, strumming, arpeggiator patterns, pause, Retina and
phone-sized input, scene recreation, and real GPU audio readback with:

```sh
cmake --build build/release --target swiftui_synth_smoke
SDL_AUDIODRIVER=dummy ./build/release/examples/swiftui_glass/swiftui_synth_smoke
```

## Oscilloscope

This uses the actual `examples/oscilloscope/oscilloscope.h` WebGPU renderer,
including its HDR phosphor accumulation, anti-aliased traces, bloom, and CRT
passes. The native pane exposes the same settings through four scrollable tabs:

- **Signal:** quadrature, sine, square, sawtooth, FM, Lissajous, noise, and audio
  file sources; frequency, ratio, phase, modulation, stable phase, display mode
  (waveform, XY, goniometer), channel layout, amplitude, and logarithmic timebase.
- **Display:** auto/normal/single-shot trigger, arm, channel, edge, threshold,
  pre-trigger and holdoff; grid, pan/zoom/reset, and 1×/4× MSAA.
- **Style:** line/particle rendering, persistence, intensity, colors, line width,
  particle density/size/jitter/velocity, hue LFO, bloom, and CRT parameters.
- **Audio:** native file picker, play/pause/stop, seek, loop, playback volume,
  and optional generator monitoring with its own volume. The generator's
  display frequency is multiplied by 440 for audible output, as in the original
  example. Audio output is off by default.

The pane's size and trigger-status slot are fixed so status text and changing
source controls do not move it. Content scrolls inside it. The renderer receives
value snapshots only when settings change. Native file selection feeds MGFX's
existing AudioPlayer decoder; supported formats are WAV, MP3, OGG, and FLAC.
Errors appear in the Audio tab.

Space freezes the oscilloscope and suspends its audio; inactive windows also suspend
audio. Switching scenes releases the oscilloscope GPU resources and stops its
audio. Parameter values are retained, but a file needs to be reopened after
switching away and back. Reset restores the current scene's default parameters;
it does not rewind the shader's time or the loaded audio file.

Command-Option-I toggles the pane. The toolbar speedometer toggles an FPS readout
(Command-Option-F): completed host render iterations averaged over half-second
intervals, rather than GPU execution time or display scanout. The prototype's
timer targets 60 FPS. In macOS full screen, the toolbar hides and reveals when
the pointer reaches the top/menu-bar area. It stays visible in normal windows.

## Embedding boundary

- `SceneParameters` owns window state. `OscilloscopePane` and `TweakPane` use
  native bindings and controls; `ParameterSlider` provides consistent layout.
- `oscilloscope_settings.h` is a plain value interface shared with Swift via the
  Objective-C header. `Oscilloscope::applySettings` is independent of ImGui.
- `MGFXSurface` wraps an NSView on macOS and a UIView on UIKit platforms.
  The host sizes both SDL's child view and MGFX's drawable, including Retina.
- `SurfaceDriver` owns the timer and renderer. It suspends inactive scenes and
  invalidates the timer before releasing MGFX.
- `JavaScriptScene` owns a replaceable MGFX JS context and records each good
  canvas frame as an SkPicture. It replays the last good picture while paused
  or displaying an error, without running JavaScript in the webview.
- `MGFXCodeEditor` wraps the existing MGFX WebView and serializes source/error
  strings as JSON before evaluating editor commands. Its callbacks and native
  view are released when the pane is removed.
- `MGFXRenderer` hides C++ behind Objective-C. It uses `Config::nativeView`,
  `setSizePixels`, and `runFrame`. Offscreen phosphor work runs before the window
  frame begins. Switching scenes installs either WebGPU or Skia callbacks.

SwiftUI/AppKit owns native event dispatch. Do not call `pollEvents` inside the
frame timer: SDL's Cocoa pump dequeues native events reentrantly and interferes
with native slider tracking. Canvas pan and zoom are exposed through native
controls rather than SDL input. All bridge calls, parameter edits, rendering,
and destruction happen on the main thread. A demanding renderer could move GPU
work to MGFX's render thread and send snapshots through `postUpdate`.

## Validation

The Sponza GPU integration test uses the same scene adapter as the SwiftUI
bridge and loads the app's packaged model. It checks nonblank/stable output,
lighting and time, camera look/walk/reset, released movement, all visualizations,
effect toggles, explicit backing-pixel resize, repeated destruction/recreation,
and WebGPU validation scopes. An optional second argument saves a GPU screenshot:

```sh
cmake --build build/release --target swiftui_sponza_smoke
./build/release/examples/swiftui_glass/swiftui_sponza_smoke \
  build/release/examples/swiftui_glass/swiftui_glass_demo.app/Contents/Resources/Sponza/Sponza.gltf \
  /tmp/sponza.png
```


The JavaScript GPU smoke test exercises the actual sample script, animation,
pause, successful hot reload, syntax/runtime errors and recovery, normal resize,
resize-event dimensions while paused, explicit host-provided backing pixels,
and repeated reloads with top-level constants:

```sh
cmake --build build/release --target swiftui_javascript_smoke
./build/release/examples/swiftui_glass/swiftui_javascript_smoke examples/swiftui_glass/Resources/scripts/bouncing_square.js
```


The optional GPU smoke target checks all 84 combinations of generated source,
display mode, trace renderer, and sample count (with/without CRT), WebGPU error
scopes, single-shot trace readback, trigger disabling, resize, and silent
generator device creation/cleanup. An optional audio path also tests loading,
play/pause/seek/stop, and invalid-file handling:

```sh
cmake --build build/release --target swiftui_oscilloscope_smoke
./build/release/examples/swiftui_glass/swiftui_oscilloscope_smoke /path/to/test.wav
```

The standalone `oscilloscope_demo` still uses the shared renderer and its ImGui
controls. MSAA resource/pipeline sample counts and held particle traces are
corrected in that shared renderer as part of this port. File visualization uses
a bounded SPSC sample ring and a rolling display history.

## iOS / visionOS scope

The shared app, model, and pane include a UIKit representable and use visionOS's
`glassBackgroundEffect` rather than the macOS/iOS glass modifier. macOS and the
iOS device build are validated; simulator/spatial hosts still need matching
native Skia archives and runtime validation. A visionOS version here is a 2D window, not an
immersive scene. This sketch does not replace the other demos' ImGui controls.

### Particle shapes

Select **Particles** in the scene toolbar for the existing 20,000-particle GPU
morphing demo. The native pane selects Sphere, Cube, Helix, or Torus and adjusts
morph speed, size, falloff, and bloom. Drag the canvas to orbit; scroll or pinch
to zoom. The toolbar pauses the simulation while keeping camera controls live.

The custom shape section accepts a JavaScript `shape(i, count)` function returning
`{x, y, z, r, g, b}` (plus the demo's optional animation fields), plain text, or SVG
path data. Apply shape reports evaluation errors in the pane. Restore selected
shape returns to the chosen preset; Reset also restores the controls and camera.

GPU verification: build `swiftui_particles_smoke`, then run
`build/release/examples/swiftui_glass/swiftui_particles_smoke` on macOS.

### Chladni plate

Select **Chladni** in the toolbar for the GPU modal synthesizer and sand plate.
Choose Steel plate, Brass gong, Glass pane, Wooden panel, or Drum skin. The native
pane controls the driver, resonance tour, plate physics, sand, volume, and gain.
Previous/Next resonance tune to modes the driver can excite; editing frequency
or turning the driver off stops the tour. Strike, Damp, and Scatter are available
in the pane. Reset restores the steel plate and default controls.

Click the plate to strike it, drag to scrape, and right-drag to reposition the
driver. Click or drag in the spectrum to tune. Touch hosts support taps and drags.
The native layout uses the full canvas on narrow screens and when controls are
hidden; a desktop sidebar is reserved only when visible and the canvas is wide
enough. The spectrum/scope strip shrinks on short viewports, and Chladni stays
inside the navigation and home-indicator safe areas on iPhone.
Pause freezes the modal/sand simulation and mutes output; switching scenes releases
the audio device, and app inactivity suspends it. Audio-device failures leave the
simulation running silently and show a message in the controls.

Build and run `swiftui_chladni_smoke` for GPU readback, presets, resonance, tour,
pause, Retina hit testing, portrait-phone layout and tuning, hidden-controls
layout, resize, audio synthesis, and recreation checks:

```bash
cmake --build build/release --target swiftui_chladni_smoke
./build/release/examples/swiftui_glass/swiftui_chladni_smoke
```
