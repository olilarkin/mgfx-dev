# Audio Visualization Architecture

How to get audio data from the real-time audio thread to the screen. Covers the data pipeline, thread safety model, and available components.

## Quick Start

The simplest path from audio file to visualization:

```cpp
#include <mgfx/mgfx_player.h>
#include <mgfx/mgfx_sender.h>
#include <mgfx/mgfx_controls_meters.h>

// 1. Create senders (global or member, lock-free SPSC queues)
mgfx::SpectrumSender<1024, 2> spectrumSender;
mgfx::BufferSender<512, 2> bufferSender;
mgfx::PeakSender<2> peakSender;

// 2. Connect player to senders (audio thread callback)
player.setSampleCallback([](const float* samples, size_t frameCount, int channels) {
    auto n = static_cast<int>(frameCount);
    spectrumSender.processBlockInterleaved(samples, n, channels);
    bufferSender.processBlockInterleaved(samples, n, channels);
    peakSender.processBlockInterleaved(samples, n, channels);
});

// 3. Drain senders and update widgets (UI thread, in render callback)
spectrumSender.process([&](const auto& data) {
    // Average channels, convert to dB, call spectrum->setSpectrum(...)
});
bufferSender.process([&](const auto& data) {
    scope->pushSamples(data.samples[0].data(), data.samples[0].size());
});
peakSender.process([&](const auto& data) {
    meterL->setValueFromAudio(linearToDb(data.peaks[0]));
});
```

See `examples/audio_visualizer/main.cpp` for the complete working version.

## Thread Safety Model

```
Audio Thread                    UI Thread
────────────                    ─────────
  │                               │
  │ processBlockInterleaved()     │
  │ ──push()──> [SPSC Queue] ──> process() ──> widget methods
  │                               │
  │ writeFFT() / writeWaveform()  │
  │ swapBuffers()                 │
  │ ──atomic──> [Triple Buffer] ──> readFFT() / readWaveform()
  │                               │
  │ pushFrame()                   │
  │ ──atomic──> [Ring Buffer]  ──> getFrame()
  │                               │
  │ setValueFromAudio()           │
  │ ──atomic──> [std::atomic]  ──> value()
```

**Rules:**
- Audio thread: no allocations, no locks, no syscalls
- Widget `pushSamples()`, `setSpectrum()`, `pushValue()` use mutexes internally — call these from UI thread only, not from audio thread
- `MeterBase::setValueFromAudio()` is the only widget method truly safe from audio thread (uses `std::atomic`)

## Three Data Paths

### 1. Sender System (`mgfx_sender.h`)

Lock-free SPSC queues, inspired by iPlug2's ISender. Best for widget-based apps.

| Sender | Collects | Triggers When | Output |
|--------|----------|---------------|--------|
| `PeakSender` | Per-channel peak amplitude | Every `processBlock` call | `PeakData` with peak per channel |
| `SpectrumSender` | FFT magnitudes (built-in SimpleFFT) | Input buffer fills FFTSize samples | `SpectrumData` with magnitudes per channel |
| `BufferSender` | Raw waveform samples | Input buffer fills BufferSize samples | `BufferData` with samples per channel |

All three accept both deinterleaved (`processBlock`) and interleaved (`processBlockInterleaved`) input. The interleaved variant avoids allocation.

**Template parameters:**

```cpp
PeakSender<MaxChannels=2, QueueSize=64>
SpectrumSender<FFTSize=1024, MaxChannels=2, QueueSize=8>
BufferSender<BufferSize=512, MaxChannels=2, QueueSize=16>
```

### 2. AudioDataBridge (`mgfx_audio.h`)

One audio producer and one UI consumer exchange preallocated buffers. The producer
can publish repeatedly while the UI reads a complete frame. Poll `hasNewData()`
or `frameCounter()` before each UI update. Either selects the latest frame and
keeps all subsequent views stable until the next poll. If you never poll, each
read selects the latest frame and the previous view expires.

```cpp
// Setup
mgfx::AudioDataBridge bridge({.fftSize = 1024, .waveformSize = 512});

// Audio thread — write to back buffer, then swap
bridge.writeFFT(magnitudes, 1024, 0);    // channel 0
bridge.writeWaveform(samples, 512, 0);
bridge.swapBuffers();                     // atomic, makes writes visible

// UI thread — read from front buffer
if (bridge.hasNewData()) {
    auto fft = bridge.readFFT(0);         // std::span<const float>
    auto wave = bridge.readWaveform(0);
}

// JS integration (requires MGFX_HAS_JS)
bridge.bindToJS(jsContext, "audioData");
// In JS: audioData.getFFT(0), audioData.getWaveform(0)
```

Unlike the Sender system, AudioDataBridge overwrites on every swap (latest-value semantics, no queue). Good when you always want the most recent frame.

### 3. SpectralHistory (`mgfx_spectral_history.h`)

Lock-free ring buffer of FFT frames. Best for multi-frame visualizations (spectrograms, waterfalls, 3D plots).

```cpp
mgfx::SpectralHistory<512, 128> history;  // 512 bins, 128 frames

// FFT thread — push completed frames
history.pushFrame(magnitudes, numBins);

// Render thread — read frames by offset
const float* current = history.getFrame(0);    // most recent
const float* prev = history.getFrame(1);       // one frame back
history.copyToBuffer(linearBuffer);             // all frames, oldest→newest
```

Used by `spectrogram_demo` and `spectral3d_demo`.

## Visualization Widgets (`mgfx_controls_meters.h`)

| Widget | Purpose | Data Input |
|--------|---------|------------|
| `VectorMeter` | Linear peak meter with clip indicator | `setValueFromAudio(dB)` |
| `VectorPeakAvgMeter` | Peak + average with peak hold | `setValuesFromAudio(peak, avg)` |
| `VectorLEDMeter` | Segmented LED meter (green/yellow/red) | `setValueFromAudio(dB)` |
| `VectorScope` | Oscilloscope (waveform, XY, Lissajous) | `pushSamples()` / `pushSamplesStereo()` |
| `VectorSpectrum` | FFT spectrum analyzer (bars/line/filled) | `setSpectrum(magnitudesDB, count)` |
| `VectorDisplay` | Rolling time-series plot | `pushValue(dB)` |
| `VectorPlot` | Function/data plotter | `setPoints()` / `setFunction()` |

**Thread safety of widget methods:**
- `setValueFromAudio()` / `setValuesFromAudio()` — atomic, safe from any thread
- `pushSamples()`, `setSpectrum()`, `pushValue()` — use mutex, call from UI thread only

## Window Functions (`mgfx_window_function.h`)

Standalone header with no widget/sender dependencies:

```cpp
#include <mgfx/mgfx_window_function.h>

std::vector<float> window(fftSize);
mgfx::computeWindow(window.data(), fftSize, mgfx::WindowType::Hann);

// Apply: samples[i] *= window[i]
```

Available types: `Rectangular`, `Hann`, `Hamming`, `BlackmanHarris`.

## AudioPlayer (`mgfx_player.h`)

File player with transport controls and visualization callback:

```cpp
mgfx::AudioPlayer player;
player.loadAudio("music.mp3");          // WAV, MP3, OGG, FLAC
player.setSampleCallback([](const float* samples, size_t frameCount, int channels) {
    // Called from audio thread with interleaved float32 samples
    // Must be lock-free
});
player.play();
```

The callback uses atomic `shared_ptr` swap for lock-free registration. Pre-allocated buffers avoid audio-thread allocation.

## Which Path to Use

| Scenario | Recommended |
|----------|-------------|
| Widget-based meters/scopes/spectrum | Sender system |
| JavaScript visualization scripts | AudioDataBridge |
| Spectrogram / waterfall / 3D history | SpectralHistory |
| Simple peak meter only | Direct `setValueFromAudio()` (no sender needed) |
| Custom WebGPU rendering with FFT | SpectralHistory + manual FFT (Signalsmith) |

## Example Apps

| Example | Data Path | Visualization |
|---------|-----------|---------------|
| `audio_visualizer` | 3 Senders | VectorScope + VectorSpectrum + VectorDisplay + VectorLEDMeter |
| `spectrogram` | Manual ring buffer + Signalsmith FFT | WebGPU spectrogram texture |
| `spectral3d` | Manual ring buffer + SpectralHistory | 12 WebGPU 3D modes (bars, waterfall, terrain, etc.) |
| `oscilloscope` | Manual | Analog phosphor-style scope |
| `waveform` | Manual | Simple waveform display |

## Files Reference

| File | Purpose |
|------|---------|
| `include/mgfx/mgfx_player.h`, `src/audio/mgfx_player.cpp` | AudioPlayer with transport and sample callback |
| `include/mgfx/mgfx_sender.h` | `Sender<T>`, `PeakSender`, `SpectrumSender`, `BufferSender`, `SimpleFFT` |
| `include/mgfx/mgfx_window_function.h` | `WindowType` enum and `computeWindow()` |
| `include/mgfx/mgfx_spectral_history.h` | `SpectralHistory<NumBins, HistorySize>` ring buffer |
| `include/mgfx/mgfx_audio.h`, `src/audio/mgfx_audio.cpp` | `AudioDataBridge` (triple-buffered, optional JS bindings) |
| `include/mgfx/mgfx_controls_meters.h`, `src/widgets/mgfx_controls_meters.cpp` | Meter and visualization widgets |
