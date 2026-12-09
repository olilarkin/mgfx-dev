# MGFX Glass Lab

An Apple app shell with a native Liquid Glass tweak pane over an embedded MGFX
canvas. The toolbar switches between **JavaScript** (default), **Oscilloscope**,
and **Shader** scenes. No ImGui UI is created by this app.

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

Xcode 26+, Skia Graphite, `MGFX_ENABLE_PLAYER=ON`, `MGFX_ENABLE_JS=ON`, and
`MGFX_ENABLE_WEBVIEW=ON` are required. The app option
defaults off and is independent of `MGFX_BUILD_EXAMPLES`. For a bundle that can
be moved outside the build tree, configure a separate build with
`MGFX_STATIC=ON`; a shared build uses build-tree rpaths. The run script also
accepts `--debug`, `--logs`, `--telemetry`, and `--verify`.

## JavaScript and transparent Monaco editor

The default scene animates `Resources/scripts/ribbons.js` using MGFX's actual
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

The JavaScript GPU smoke test exercises the actual sample script, animation,
pause, successful hot reload, syntax/runtime errors and recovery, normal resize,
resize-event dimensions while paused, explicit host-provided backing pixels,
and repeated reloads with top-level constants:

```sh
cmake --build build/release --target swiftui_javascript_smoke
./build/release/examples/swiftui_glass/swiftui_javascript_smoke examples/swiftui_glass/Resources/scripts/ribbons.js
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
`glassBackgroundEffect` rather than the macOS/iOS glass modifier. macOS is the
validated target; mobile/spatial hosts still need matching native Skia archives
and device/simulator validation. A visionOS version here is a 2D window, not an
immersive scene. This sketch does not replace the other demos' ImGui controls.
