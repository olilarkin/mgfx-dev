# Three.js on native MGFX

Build `js_canvas_demo` with JavaScript and Graphite enabled. From the repository root, install the pinned Three.js r180 package and launch the example.

```sh
npm ci --prefix examples/three_js
./build/release/js_canvas_demo examples/three_js/main.js
```

Drag to orbit and scroll to zoom. The example uses the same ES module imports and animation loop as a browser project. Only package installation needs npm. MGFX runs the script in QuickJS and submits WebGPU commands to Dawn.

## Experimental WebGL

WebGL runs on [ANGLE](https://github.com/google/angle) and is off by default. Enable it on macOS, Windows or Linux with `-DMGFX_ENABLE_WEBGL=ON`, or with `WEBGL=1` for the make targets:

```bash
make release WEBGL=1
```

- **macOS**: ANGLE's Metal backend is built from source, at the revision that the pinned Skia uses. The first configure downloads about 60 MB of sources with git, and the first build takes about a minute longer. ANGLE is linked into `libmgfx` with hidden symbols, so there is nothing more to distribute. Static builds work too.
- **Linux**: ANGLE's OpenGL backend is built from source, at the same revision, and linked into `libmgfx` the same way. It runs on the driver's surfaceless EGL platform (Mesa, or NVIDIA's EGL), which ANGLE opens at run time, so the build needs only zlib and nothing more is distributed. No X11 or Wayland connection is used.
- **Windows** uses ANGLE from the Skia GPU archive. Ship `libEGL.dll` and `libGLESv2.dll` beside the executable even with static MGFX. Shared builds also need `mgfx.dll` and `SDL3.dll`. See [Windows packaging](../../docs/README.md#distributing-a-windows-app).

Other platforms, and builds without the option, keep the WebGPU path.

With WebGL enabled, `import * as THREE from 'three'` loads the standard r180 module. Use `new THREE.WebGLRenderer()` and call `render()` synchronously. Import WebGPU-specific classes and TSL from `three/webgpu` and `three/tsl` explicitly. Run the [animated example](webgl.js), the [ray-marched black hole](webgl_blackhole.js), the [unreal bloom example](webgl_unreal_bloom.js) from the three.js site (it downloads its model) or the [shader and resize test](webgl_smoke.js) after installing Three.js above.

```bash
./build/release/js_canvas_demo examples/three_js/webgl.js
./build/release/js_canvas_demo examples/three_js/webgl_smoke.js --headless --frames 4
```

Scripts can also request `canvas.getContext('webgl2')`, `'webgl'` or `'experimental-webgl'`. The implementation covers common GLSL shaders, vertex and index buffers, uniforms, instancing, RGBA8 textures, framebuffer operations and pixel readback. Each WebGL canvas owns an independent ANGLE context with fixed RGBA, depth and stencil configuration. Requesting `antialias: true` tries four samples with a fallback to the default configuration. Check `gl.getContextAttributes().antialias` for the actual result. The available extensions are `EXT_color_buffer_float`, `EXT_color_buffer_half_float`, `OES_texture_float_linear` and `EXT_texture_filter_anisotropic`, which is enough for `EffectComposer` and its HDR passes. Other context options, further extensions and advanced WebGL 2 features such as transform feedback and uniform blocks are unsupported. The API and validation are partial. Use trusted scripts.

ANGLE renders into an offscreen buffer. Presentation reads pixels back to the CPU each frame and draws them through the MGFX canvas. Lower the renderer pixel ratio for large scenes. The buffer limit is 16,777,216 pixels.

## Run your own WebGPU scene

Install `three@0.180.0` in your project and pass its entry script to `js_canvas_demo`. MGFX looks for `node_modules/three` beside that script and in parent directories. The supported Three.js imports are `three/webgpu`, `three/tsl`, `three/addons/...` and `three`. MGFX also recognizes [PixiJS](../pixi_js/README.md). It does not interpret HTML import maps or install npm packages.

```js
import * as THREE from 'three/webgpu';

const renderer = new THREE.WebGPURenderer({ antialias: true });
renderer.setPixelRatio(window.devicePixelRatio);
renderer.setSize(window.innerWidth, window.innerHeight);
document.body.appendChild(renderer.domElement);

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(60, innerWidth / innerHeight, 0.1, 100);
camera.position.z = 3;
const cube = new THREE.Mesh(new THREE.BoxGeometry(), new THREE.MeshNormalMaterial());
scene.add(cube);
await renderer.setAnimationLoop(time => {
    cube.rotation.y = time * 0.001;
    renderer.render(scene, camera);
});
```

For a single draw, call `await renderer.init()` before `renderer.render(scene, camera)`. The document canvas keeps its contents until the next draw.

## Load models and textures

Paths are relative to the entry script. Keep the model's external buffers and textures in their original relative locations. This example uses the standard r180 loaders with your own files.

```js
import * as THREE from 'three/webgpu';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { HDRLoader } from 'three/addons/loaders/HDRLoader.js';

const scene = new THREE.Scene();
const [model, environment] = await Promise.all([
    new GLTFLoader().loadAsync('models/scene.glb'),
    new HDRLoader().loadAsync('textures/studio.hdr')
]);
environment.mapping = THREE.EquirectangularReflectionMapping;
scene.background = scene.environment = environment;
scene.add(model.scene);
```

For custom loaders, use `await fetch('res://models/mesh.bin')`, check `response.ok`, then call `await response.arrayBuffer()`. MGFX also supports relative files, data URLs, temporary blob URLs and native HTTP(S) asset reads. See [asset loading APIs](../../old_docs/webgpu-js-api.md#asset-loading) for transport availability and limitations.

## Compatibility

- The example dependency stays pinned to r180. For newer builds such as r188, the runtime and CLI packager resolve the shared `build/three.nodes.js` imported by `three/webgpu` and `three/tsl`. Use the matching core, nodes, renderer, TSL and add-on files from one version. A separate copy of the nodes module beside your sketch is unnecessary.
- WebGPU pipeline creation can use `device.pushErrorScope("validation")` and `await device.popErrorScope()`. A pop resolves to a captured GPU error with a message, or to `null`. The other filters are `"out-of-memory"` and `"internal"`. Balance pushes and pops in reverse order. MGFX shares a native device across the script's device wrappers.
- When the shared device supports `core-features-and-limits`, Three.js can use independent blending for multiple render targets and enable multisampling. Each color target keeps its own blend state and write mask. Use `null` for the same unused slot in both the pipeline and the pass.
- Check `adapter.features` for `float32-filterable`, `float32-blendable` and `rg11b10ufloat-renderable`. Three.js requests the available features automatically. For a custom device, include the ones you need in `requestDevice({requiredFeatures})`. An unsupported feature rejects the request. The wrappers share one native device, so their feature sets guide selection of supported rendering paths without isolating native capabilities.
- For depth-only rendering, pair an empty `fragment.targets` array with `colorAttachments: []` and a depth/stencil attachment. The fragment shader still runs, so it can discard fragments or write depth.
- Use `await shaderModule.getCompilationInfo()` for WGSL diagnostics. Each entry in `messages` includes the severity, message and source location. Offsets and lengths use JavaScript UTF-16 code units. Pipeline validation can fail even when the shader has no compilation messages.
- In builds without WebGL, MGFX aliases `WebGLRenderer` from `three` to Three's `WebGPURenderer`. Initialization is asynchronous. Calling `render()` before initialization can log a Three.js warning. GLSL materials require the WebGL build.
- For a 3D render target, use a 3D view and set `depthSlice` on each color attachment. Use `0` for the first slice. For a 2D array, select the layer on the view and omit `depthSlice`.
- Document canvases have independent WebGPU drawing buffers. One fills the native window. MGFX presents multiple buffers side by side in configuration order, with widths proportional to their pixel widths. This layout does not interpret CSS. Set each buffer size on resize as in [main.js](main.js). For WebGL, append the canvases to `document.body` to present them side by side in attachment order. A single unattached renderer is also supported. Drawing directly to the global WebGL canvas takes precedence. The global `canvas` retains its logical dimensions for 2D scripts.
- The runtime provides canvas and image creation, mouse-backed pointer events, wheel input and animation frames. General HTML layout, Web Workers and video decoding remain unavailable. Models requiring worker-based Draco or KTX2 decoders need further integration. Device loss notifications are unavailable.

## Native checks

`npm run test:assets --prefix examples/three_js` checks the native loader path, including a generated GLB with an embedded PNG, GPU readback, HDR, cancellation and a loopback HTTP server. Set `MGFX_JS_DEMO` to an absolute executable path for another build. The HTTP check requires a native HTTP transport.

```sh
./build/release/js_canvas_demo examples/three_js/smoke.js --headless --frames 6 --width 300 --height 200 --screenshot build/three-smoke.jpg
./build/release/js_canvas_demo examples/three_js/main.js --headless --frames 12 --screenshot build/three-knot.jpg
```

Check for `Three.js smoke test passed` and no JavaScript or WebGPU errors. The test verifies module identity and buffer readback. Its screenshot should show a textured cube after one draw. The second capture should show a lit cyan knot against a dark blue background.

## Three.js r188 CLI regression suite

The [r188 baseline](benchmark/r188/baseline.json) records each of the 620 examples from Three.js `0fe7e6bb91025073059da5e532e569a2e0f377a0` on macOS arm64 with MGFX `51c2578` from [PR #127](https://github.com/olilarkin/mgfx-dev/pull/127). The original r180 example and visual benchmark remain available below.

Use Node.js 22.11 or newer, Git, a GPU session with symlink support and a QuickJS CLI with WebGL and WebGPU enabled. The harness executes code from a trusted local Three.js checkout, including the upstream image comparator. It verifies the commit and checks for tracked changes. Use a separate worktree if your development checkout has moved.

```sh
# From the MGFX repository root
make cli
npm ci --prefix examples/three_js
npm test --prefix examples/three_js

# If needed, create a pinned worktree from a local clone containing the commit
git -C ../three.js worktree add --detach "$PWD/build/three-r188-source" 0fe7e6bb91025073059da5e532e569a2e0f377a0
THREE="$PWD/build/three-r188-source"

# Eleven representative WebGL and WebGPU examples, then the full suite
npm run benchmark:r188 --prefix examples/three_js -- --source "$THREE" --smoke
npm run benchmark:r188 --prefix examples/three_js -- --source "$THREE"

# Repeat selected cases on one worker
npm run benchmark:r188 --prefix examples/three_js -- --source "$THREE" --jobs 1 webgpu_mrt_mask webgpu_depth_texture
```

Set `THREE` to an existing absolute checkout path to skip the worktree step. Use `--exe PATH` for another CLI or `--output DIR` to change the report parent. npm resolves relative paths inside `examples/three_js`. Each run creates a fresh folder under `build/three-r188/` by default. Open `index.html` to filter regressions and compare captures, references, differences and logs. The folder also contains `changes.json`, `results.json`, `matrix.csv` and an API presence probe in `surface.json`. Generated files stay local.

| Mode | Baseline draws | Baseline visual matches |
| --- | ---: | ---: |
| Stock inline modules with draw instrumentation | 46 | Timing varies, informational only |
| Adapted modules with deterministic timing and page stand-ins | 344 | 202 |
| WebGPU subset of adapted modules (256 cases) | 158 | 111 |

Both modes run all selected examples, including upstream exceptions, in separate processes with four workers by default (`--jobs 1` through `6`). Each process has 20 seconds to capture eight frames at 800×500. A draw needs a graphics draw call, a WebGPU submission when applicable, a capture and no detected errors. Adapted mode also supplies local import aliases, basic containers, inline shader text and replacements for GUI, stats and inspector panels. It leaves the graphics implementations intact. For visual checks the upstream box filter reduces opaque RGB to 400×250. A match needs a non-flat frame with fewer than 100 pixels over the 0.1 distance threshold.

The suite exits nonzero for lost draws, lost adapted matches, newly flat adapted draws, WebGPU device errors, new timeouts, crashes, capture or harness failures and incomplete results. The known adapted `webgpu_custom_fog` timeout stays visible. Two light-probe smoke cases still hit the GUI adapter’s missing `debounce()` method. They check for the return of GPU validation errors before that point. Improvements never offset regressions. Stock screenshots, failure categories and API presence are diagnostic. Short native runs cannot establish browser or interactive parity.

To review a change, repeat the affected cases and inspect the logs and images on comparable hardware. Keep the saved baseline unchanged during diagnosis. When adopting a new baseline, review the full run, update the affected expectations and commit ID in `baseline.json` and adjust the counts in this document and `regression.test.mjs` together.

## Upstream visual regression tests

Build the current `js_canvas_demo` in `build/release` and install the example dependencies as above. The harness requires Node.js 22 or later, curl and tar. The first run downloads the [r180 source archive](https://github.com/mrdoob/three.js/tree/r180), checks its SHA-256 digest and extracts the examples, assets and upstream test configuration under `build/three-benchmark`. Allow about 2 GB of free space. Later runs use the cached archive.

```sh
# Check the image comparator, then run the upstream WebGPU selection
npm test --prefix examples/three_js
npm run benchmark --prefix examples/three_js

# Include upstream exclusions and run two independent native processes at a time
npm run benchmark --prefix examples/three_js -- --all --jobs 2

# Run individual examples without UI adapters
npm run benchmark --prefix examples/three_js -- --strict webgpu_camera webgpu_layers
```

Open `build/three-benchmark/report/index.html` to filter results, compare images and inspect native logs. The same directory contains `results.json` with a row per example. Strict mode writes to `strict/`. Use `--output PATH` to preserve separate runs and `--exe PATH` to test another build. Relative arguments resolve from the example directory when using npm. A failed case returns exit code 1 unless `--report-only` is set.

The harness selects HTML files using the [r180 Puppeteer runner](https://github.com/mrdoob/three.js/blob/r180/test/e2e/puppeteer.js) and its exception list. It extracts inline ES modules, preserves relative asset paths and runs each in a fresh native process with a 20-second timeout. The default headless adapters replace lil-gui and stats imports, provide simple page containers and click start buttons. These substitutions appear in the report. Strict mode omits them. Neither mode provides networking or changes scene shaders or geometry.

Both modes seed random numbers, isolate UUID generation and advance the first two animation callbacks at 16 ms intervals. MGFX captures the eighth host frame at 800×500 physical pixels. Jimp scales its opaque RGB output to 400×250. Pixelmatch compares it against the upstream JPEG at threshold 0.1. A pass requires a GPU submission, no detected script or device errors and strictly fewer than 0.3% different pixels.

This is a native compatibility measurement. Browser loading and video timing, platform differences and backend-specific rendering can all affect comparisons. The harness uses a fixed frame budget in place of Puppeteer's network-idle wait. An image mismatch alone does not identify a renderer bug.
