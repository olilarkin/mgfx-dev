# WebGPU native execution provider in ONNX Runtime: full status report

**ONNX Runtime's WebGPU execution provider is fully merged into the main branch and under rapid, active development — but it remains officially labeled "experimental" as of April 2026.** The native (non-browser) WebGPU EP, powered by Google's Dawn library, shipped in pre-built Node.js packages starting with ORT v1.22 (mid-2025) and now supports Windows, macOS, and Linux. It represents a major architectural shift: the same C++ WebGPU compute kernels run both in browsers and natively on desktop, mobile, and server environments. Transformers.js v4, released in February 2026, builds directly on this capability to enable GPU-accelerated inference in Node.js, Bun, and Deno for the first time. Performance optimizations like Flash Attention 2, SubGroupMatrix MatMulNBits, and graph capture have made the EP competitive with llama.cpp for certain transformer workloads on Apple Silicon.

## From browser-only to cross-platform native EP

The WebGPU story in ONNX Runtime has two distinct chapters. The original implementation, merged as PR #14579 in 2023, was **JSEP (JavaScript Execution Provider)** — a bridge from WebAssembly to the browser's WebGPU JavaScript API. This was browser-only by design. The native WebGPU EP began with PR #22318 (October 2024), a foundational checkin that established the build system integration and CI pipelines for a true C++ execution provider using Dawn directly. Since then, **over 50 PRs** have landed adding operator kernels, Flash Attention, quantization support, and platform-specific optimizations.

The EP is registered as **`WebGpuExecutionProvider`** in the runtime. The CMake option `onnxruntime_USE_WEBGPU` (off by default) enables it. When built, it appears alongside `CPUExecutionProvider` in the available providers list. The migration from JSEP to the unified native EP is ongoing — PR #23913 (March 2025) enabled building the WebGPU EP in WebAssembly builds, and a WIP PR #23697 tracks the full migration so that browser environments will eventually use the same C++ EP rather than JSEP.

## C++ API access and build process

The WebGPU EP is accessible through ONNX Runtime's C and C++ APIs, though it uses the newer **generic `SessionOptionsAppendExecutionProvider_V2` mechanism** rather than having a dedicated `OrtSessionOptionsAppendExecutionProvider_WebGPU()` function. In Python, usage is straightforward: `providers=['WebGpuExecutionProvider', 'CPUExecutionProvider']`. In C++, you pass the provider name as a string with key-value configuration options.

Building from source requires the `--use_webgpu` flag passed to `build.py`:

```bash
# Native build with WebGPU EP
python build.py --config Release --parallel --use_webgpu --build_shared_lib

# With Python wheel
python build.py --config Release --parallel --use_webgpu --build_shared_lib --enable_pybind --build_wheel
```

The build system exposes extensive CMake configuration options introduced in ORT v1.21 (March 2025):

- **`onnxruntime_USE_EXTERNAL_DAWN`** — treat Dawn as an external dependency rather than linking it at build time
- **`onnxruntime_BUILD_DAWN_MONOLITHIC_LIBRARY`** — produce a single `webgpu_dawn.dll` shared library
- **`onnxruntime_ENABLE_DAWN_BACKEND_VULKAN`** and **`onnxruntime_ENABLE_DAWN_BACKEND_D3D12`** — select specific GPU backends
- **`onnxruntime_CUSTOM_DAWN_SRC_PATH`** — use a local Dawn source checkout
- **`onnxruntime_BUILD_WEBGPU_EP_STATIC_LIB`** — build WebGPU EP as a static library for embedding

A critical caveat: **pre-built pip and NuGet packages do not include WebGPU EP**. Users must build from source for C++ or Python access. A nightly `onnxruntime-webgpu` Python package exists on PyPI (v1.25.0-dev), but stable releases do not yet bundle it. GitHub issue #26295 (opened late 2025) specifically requests better documentation for this gap.

## Dawn is fetched and built automatically, with custom patches

ONNX Runtime integrates Google Dawn through **CMake FetchContent** — Dawn source code is downloaded automatically during the build process. It is not a git submodule nor a vcpkg package. The build system shares protobuf and abseil dependencies between ORT and Dawn to minimize binary size and avoid conflicts.

ORT applies **custom patches** to Dawn (stored in `cmake/patches/dawn/`), including fixes for buffer destruction behavior, re-enabling FP16 support on NVIDIA Vulkan (which Dawn disables due to CTS test issues), and cross-compilation fixes for the DirectX Shader Compiler. The Dawn dependency is periodically bumped — PR #23494 (January 2025) updated to a version where several ORT-specific changes had been upstreamed.

On Windows, a typical build produces four key binaries: `onnxruntime.dll` (~13 MB), `webgpu_dawn.dll` (~5.6 MB), `dxcompiler.dll` (~17 MB), and `dxil.dll` (~1.5 MB). The Dawn library maps to platform-specific backends: **D3D12 on Windows, Metal on macOS/iOS, and Vulkan on Linux/Android**. PR #24308 (April 2025) extended build support to Android and iOS.

## Experimental but increasingly capable

The WebGPU EP carries the "experimental" label across all official documentation. The npm package for onnxruntime-web states "WebGPU backend is still an experimental feature," and the build docs note instructions may change. Yet the EP is functional, widely deployed through Transformers.js, and receiving heavy investment.

**Operator coverage spans roughly 95+ operators**, including the critical transformer building blocks: MatMul, Conv (2D only), Softmax, LayerNormalization, and all standard activations. Microsoft-specific contrib operators are particularly well-optimized: **GroupQueryAttention, MultiHeadAttention, MatMulNBits, RotaryEmbedding, and QMoE** all have dedicated WebGPU implementations. PR #24045 (March 2025) filled in remaining reduction operators. A WIP PR #24023 adds GEMM support.

Known limitations include no Conv3d support, incomplete attention masking in some operators, no RNN/LSTM/GRU operators, and missing many `ai.onnx.ml` operators (tree-based models). Unsupported operators fall back to CPU automatically. Occasional regressions between versions have been reported — issue #23183 noted that upgrading from ORT 1.20 to 1.21 broke Segment Anything models, and issue #26690 flagged an FP16 Slice regression in 1.24-dev. Issue #27809 (March 2026) reported that CPU EP was **4× faster** than WebGPU EP for a Qwen3-ASR model, highlighting that small or memory-bound models may not benefit from GPU acceleration.

Performance for compute-intensive models is strong: **19× faster than WASM for Segment Anything encoding** (official Microsoft benchmark), and the SubGroupMatrix MatMulNBits implementation on Metal (PR #23729) achieved **9× faster matrix multiplication**, bringing Phi 3.5 prefill performance on par with llama.cpp on macOS. Flash Attention 2 (PR #23576) delivered a **2.2× prefill speedup** on Intel Alderlake. Against native CUDA, WebGPU is expectedly slower (6-14× reported by community), but that comparison misses the point — the EP targets portability across all GPU vendors without vendor-specific drivers.

## Transformers.js v4 bridges browser and native WebGPU

Transformers.js v4, released as a preview on February 9, 2026, makes the native WebGPU EP its headline feature. The architecture is elegantly unified: when running in a browser, Transformers.js uses **onnxruntime-web** with the C++ WebGPU runtime compiled to WASM, calling the browser's WebGPU API. When running in Node.js, Bun, or Deno, it uses **onnxruntime-node** with the same C++ WebGPU runtime running natively via Dawn. The same `device: 'webgpu'` API works in both environments.

The onnxruntime-node npm package ships with pre-built WebGPU support for **Windows x64/arm64 and macOS x64/arm64**. Linux x64 support requires building from source. The v4 codebase explicitly assumes Node.js supports WebGPU and falls back gracefully when it doesn't. This is a significant shift from v3 (October 2024), which offered WebGPU only in Chromium browsers. The Hugging Face blog reports benchmarks like **GPT-OSS 20B (q4f16) running at ~60 tokens/second on M4 Pro Max**.

## 2024–2026 development is accelerating

The most significant recent milestones paint a picture of rapid maturation:

- **October 2024**: Initial WebGPU EP checkin (PR #22318) — stub with no kernels
- **December 2024**: First Flash Attention implementation (PR #22932)
- **February 2025**: Flash Attention 2 (PR #23576), SubGroupMatrix MatMulNBits for Metal (PR #23729)
- **March 2025**: WebGPU EP enabled in WASM builds (PR #23913), remaining reduction ops (PR #24045)
- **April 2025**: Android/iOS build support (PR #24308), Dawn API overhead optimizations (PRs #24315, #24329), Node.js packaging updates (PR #24301)
- **July 2025**: EP Plugin API integration begins (PR #25705) — will allow WebGPU EP as a loadable shared library plugin
- **August 2025**: Flash Attention WGSL templates (PR #25722), Qualcomm GPU fixes (PR #25730)
- **February 2026**: ORT v1.24.1 ships with graph capture, Split-K MatMul, qMoE support, WGSL templates

The Plugin API work (PR #25705) is architecturally important: it introduces `--use_webgpu shared_lib` as a build flag, moving toward WebGPU EP as a dynamically loadable plugin rather than a compile-time dependency. This would let users add WebGPU support to existing ORT installations without rebuilding. Intel's Web Graphics Team is actively co-developing support for **Xe Matrix Extensions (XMX)** through Dawn's experimental subgroup matrix extension, targeting hardware-accelerated matrix operations on Intel GPUs.

## Conclusion

The WebGPU EP in ONNX Runtime occupies an unusual position: officially experimental, yet powering production workloads through Transformers.js v4 across thousands of applications. The technical foundation is solid — it's merged into main, has extensive operator coverage, and leverages Dawn for true cross-platform GPU access without vendor lock-in. Three practical gaps remain: **pre-built packages don't include it** (forcing source builds for C++/Python users), **documentation for native usage is sparse**, and **occasional regressions between versions** mean it requires more careful version management than mature EPs like CUDA or DirectML. The trajectory is clearly toward production readiness — the Plugin API migration, expanding platform support (Android, iOS), and performance optimizations closing the gap with native inference engines suggest the "experimental" label may not last much longer. For developers willing to build from source or use the Node.js packages, the native WebGPU EP already delivers meaningful GPU acceleration across all major operating systems and GPU vendors through a single, unified API.
