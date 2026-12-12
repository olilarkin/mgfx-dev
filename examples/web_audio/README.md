# Web Audio engine comparison

Two standalone probes run [the same Web Audio script](phrase.js) through
MGFX's `modules/jsengine` (QuickJS) and the same small [API adapter](api.js).
They have their own CMake project. The default MGFX build excludes both engines. For the optional native LabSound integration see [p5.js sound](../p5_js/README.md#experimental-native-sound).

* [LabSound](https://github.com/LabSound/LabSound/tree/b5de2522b64a382f9e4e14520ecd395d068d1cda)
  uses a null device and the public `AudioDestinationNode::offlineRender`.
  [lab.cpp](lab.cpp) pulls one 128-frame quantum at a time and retains any tail.
* [web-audio-api 1.8.0](https://docs.rs/crate/web-audio-api/1.8.0) is the Rust
  engine used by [node-web-audio-api](https://github.com/ircam-ismm/node-web-audio-api).
  [bridge.rs](bridge.rs) exposes the [same C ABI](bridge.h) without Node or N-API.
  Cargo builds a static library with default audio backends disabled. CMake appends
  one method to the extracted crate's offline context to reach its private
  block renderer. The registry copy is untouched. Its renderer buffers partial
  quanta internally. Recheck that patch when updating the crate.

Both support a single static 48 kHz mono graph, sine oscillators, gain,
connections, scheduled start and stop, parameter assignment at time zero,
`setValueAtTime` and linear ramps. The JavaScript context is destroyed before
rendering. The host owns the graph and calls the renderer synchronously.
Use trusted scripts only. This experiment does not implement full Web Audio,
p5.sound, AudioWorklet, live JS edits, or an iPlug plugin.

## Build and test

Tested with Windows x64, MSVC 2022, Ninja, CMake 4.4, and Rust 1.94 MSVC.
Initialize MGFX's jsengine and QuickJS submodules first. The first configure
downloads hash-pinned source archives. Cargo uses [Cargo.lock](Cargo.lock).
Run from the repository root in a Visual Studio developer PowerShell.

```powershell
cmake -S examples/web_audio -B build/wa -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/wa --target wa_lab wa_rust
ctest --test-dir build/wa -R "^wa_" --output-on-failure
Push-Location build/wa
python compare.py
Pop-Location
```

For just one backend, configure with `-DWA_RUST=OFF` or `-DWA_LAB=OFF`
and build the remaining target. The two-engine comparison needs both.
If using the project-local rustup installation created for the Windows test,
set these variables in the build shell first, from the repository root.

```powershell
$env:RUSTUP_HOME = "$PWD/build/wa/rustup"
$env:CARGO_HOME = "$PWD/build/wa/cargo"
```

For callback tests, add the following options to the configure command
after building MGFX's SDL3 dependency. A separate SDL3 CMake package works too.

```powershell
cmake -S examples/web_audio -B build/wa -DWA_STREAM=ON "-DSDL3_DIR=$PWD/build/release/modules/SDL"
```

Rebuild and run CTest again. The two extra tests use SDL's dummy audio driver.
To play through the default device, run either executable from the build
directory with `--play`, e.g. `./wa_lab.exe phrase.js lab.wav --play`.
This renders a fresh graph inside the SDL callback and compares the samples
with the fixed-block reference. The probe always renders two seconds.

## Audition in MGFX

After CTest or `compare.py`, use the existing [p5 runner](../p5_js/README.md)
with SFX enabled. CMake copies the [sketch](../p5_js/sketches/compare.js) to the build
directory beside the WAVs.

```powershell
./build/release/js_canvas_demo.exe --p5 build/wa/compare.js
```

Click either waveform or press A or B. This sketch plays the two pre-rendered
WAVs with MGFX Audio and displays their measured envelopes. The playhead
uses the sketch clock. The callback tests above exercise native graph rendering.

## What the tests measure

Each probe renders the same script twice, first in 128-frame blocks, then
with host requests cycling through 17, 64, 127, 128, 191, 256 and 511 frames.
It checks finite, non-silent output and a maximum within-engine difference
below 0.00001 before quantization. [compare.py](compare.py) also checks
pitch, envelope levels, silent boundaries and cross-engine PCM16 agreement.
[chord.js](chord.js) verifies two overlapping sources with start/stop times
inside a quantum.

On this Windows machine, all six tests passed. Each backend matched its own
reference exactly, including all 96,000 samples delivered over 94 SDL dummy
callbacks. The phrase differed between engines by at most one PCM16 unit.
The figures below are medians of seven release runs. Timings cover individual
variable-size render calls, excluding the first call, JavaScript setup,
device I/O and WAV writing. They are workload-specific, not latency guarantees.

| Probe | EXE bytes including QuickJS, excluding SDL3.dll | Median | 99th percentile |
| --- | ---: | ---: | ---: |
| LabSound | 3,889,152 | 2.0 µs | 8.4 µs |
| Rust | 3,203,584 | 2.3 µs | 9.5 µs |

LabSound has the simpler integration for this C++ host. Before using either
in a plugin, check real-time safety with live graph changes. LabSound takes
a render mutex in `pull_graph`. The Rust offline context uses unbounded queues
and its block interface is private. Neither test establishes allocation-free
or lock-free execution, device latency, or real-time scheduling under load.
