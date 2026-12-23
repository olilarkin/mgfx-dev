// MGFX on the web: have a WebGPU device ready before the module runs.
//
// The browser hands out adapters and devices through promises. MGFX is built
// without Asyncify, so C++ cannot wait for one; instead this file (linked into
// every target that uses the mgfx library, as an Emscripten --pre-js) requests
// them while the module loads and holds back main() / the module's ready
// promise until they arrive. mgfx::Context then imports them synchronously.
//
// A page that already has a device can skip the request by setting, before the
// module is created:
//   Module.preinitializedWebGPUDevice   (GPUDevice, required)
//   Module.preinitializedWebGPUAdapter  (GPUAdapter, optional)
// Module.mgfxAdapterOptions is passed to navigator.gpu.requestAdapter().

Module['preRun'] = Module['preRun'] || [];
if (typeof Module['preRun'] == 'function') Module['preRun'] = [Module['preRun']];

Module['preRun'].push(() => {
  if (Module['preinitializedWebGPUDevice']) return;

  if (typeof navigator == 'undefined' || !navigator.gpu) {
    err('MGFX: this browser has no WebGPU (navigator.gpu is missing)');
    return;
  }

  // Optional features Skia Graphite and MGFX's own pipelines use when present.
  var wantedFeatures = [
    'dual-source-blending',
    'depth32float-stencil8',
    'depth-clip-control',
    'float32-filterable',
    'float32-blendable',
    'rg11b10ufloat-renderable',
    'bgra8unorm-storage',
    'indirect-first-instance',
    'texture-compression-bc',
    'texture-compression-etc2',
    'texture-compression-astc',
    'timestamp-query',
  ];

  addRunDependency('mgfx-webgpu');
  navigator.gpu.requestAdapter(Module['mgfxAdapterOptions'])
    .then((adapter) => {
      if (!adapter) throw new Error('no WebGPU adapter available');
      Module['preinitializedWebGPUAdapter'] = adapter;
      return adapter.requestDevice({
        requiredFeatures: wantedFeatures.filter((f) => adapter.features.has(f)),
      });
    })
    .then((device) => {
      device.addEventListener('uncapturederror', (e) => {
        err('MGFX: WebGPU error: ' + e.error.message);
      });
      device.lost.then((info) => {
        if (info.reason != 'destroyed') err('MGFX: WebGPU device lost: ' + info.message);
      });
      Module['preinitializedWebGPUDevice'] = device;
    })
    .catch((e) => {
      // Continue without a device: mgfx::Context reports the failure.
      err('MGFX: WebGPU is unavailable: ' + e.message);
    })
    .then(() => removeRunDependency('mgfx-webgpu'));
});
