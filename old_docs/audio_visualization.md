# Audio Visualization Architecture

How to get audio data from the real-time audio thread to the screen. Covers the data pipeline, thread safety model, and available components.

## Quick Start

These fragments share three long-lived senders. Create them before registering the callback and keep them alive until the callback has stopped. The example uses a stereo player.

```cpp
#include <mgfx/mgfx_player.h>
#include <mgfx/mgfx_sender.h>
#include <mgfx/mgfx_controls_meters.h>

// 1. Define these senders at namespace scope before starting playback.
mgfx::SpectrumSender<1024, 2> spectrumSender;
mgfx::BufferSender<512, 2> bufferSender;
mgfx::PeakSender<2> peakSender;

// 2. Register on the control thread. The lambda runs on the audio thread.
player.setSampleCallback([](const float* samples, size_t frameCount, int channels) {
    auto n = static_cast<int>(frameCount);
    spectrumSender.processBlockInterleaved(samples, n, channels);
    bufferSender.processBlockInterleaved(samples, n, channels);
    peakSender.processBlockInterleaved(samples, n, channels);
});

// 3. Drain on the thread that owns and draws the widgets.
spectrumSender.process([&](const auto& data) {
    // Average channels, convert to dB, call spectrum->setSpectrum(...)
});
bufferSender.process([&](const auto& data) {
    scope->pushSamples(data.samples[0].data(), data.samples[0].size());
});
peakSender.process([&](const auto& data) {
    meterL->setValue(linearToDb(data.peaks[0]));
});
```

See `examples/audio_visualizer/main.cpp` for the complete working version.

## Thread Safety Model

Use a preallocated single-producer, single-consumer (SPSC) queue for
each stream. Only the producer calls `processBlock` or
`processBlockInterleaved`. Only the consumer calls `process` or `transmit`.

```text
Audio callback  →  SPSC queue  →  widget owner  →  draw
```

Keep allocation, locks, system calls and widget updates out of the callback.
`Context::postUpdate()` acquires a mutex and can allocate. Window invalidation
can also lock. With an on-demand render thread, use a host UI timer to
request frames while audio is active and drain the queue on the render
thread. In a standalone app, drain it in the regular frame callback.

## Transport and storage

### 1. Sender System (`mgfx_sender.h`)

Lock-free SPSC queues, inspired by iPlug2's ISender. Best for widget-based apps.

| Sender | Collects | Triggers When | Output |
|--------|----------|---------------|--------|
| `PeakSender` | Per-channel peak amplitude | Every `processBlock` call | `PeakData` with peak per channel |
| `SpectrumSender` | FFT magnitudes (built-in SimpleFFT) | Input buffer fills FFTSize samples | `SpectrumData` with magnitudes per channel |
| `BufferSender` | Raw waveform samples | Input buffer fills BufferSize samples | `BufferData` with samples per channel |

All three accept both deinterleaved (`processBlock`) and interleaved (`processBlockInterleaved`) input. The interleaved variant avoids allocation.

**Default template arguments**

```cpp
mgfx::PeakSender<2, 64> peaks;              // channels, queue capacity
mgfx::SpectrumSender<1024, 2, 8> spectra;   // FFT size, channels, capacity
mgfx::BufferSender<512, 2, 16> samples;     // buffer size, channels, capacity
```

### 2. AudioDataBridge (`mgfx_audio.h`)

One audio producer and one UI consumer exchange preallocated buffers. The producer
can publish repeatedly while the UI reads a complete frame. Poll `hasNewData()`
or `frameCounter()` before each UI update. Either selects the latest frame and
keeps all subsequent views stable until the next poll. If you never poll, each
read selects the latest frame and the previous view expires.

```cpp
// Set up on the UI thread before starting playback.
// A 1024-point SpectrumSender produces 512 magnitude bins per channel.
mgfx::AudioDataBridge bridge({.fftSize = 512, .waveformSize = 512});

// On the producer thread, after collecting 512 bins and 512 samples
bridge.writeFFT(magnitudes, 512, 0);     // channel 0
bridge.writeWaveform(samples, 512, 0);
bridge.swapBuffers();                     // atomic, makes writes visible

// On the UI thread. The spans stay valid until the next poll.
if (bridge.hasNewData()) {
    auto fft = bridge.readFFT(0);         // std::span<const float>
    auto wave = bridge.readWaveform(0);
}
```

For JavaScript builds, call `bridge.bindToJS(jsContext, "audioData")` during
UI setup before starting audio. Run the script's `audioData.getFFT(0)`
and `audioData.getWaveform(0)` reads on the UI thread.

### 3. SpectralHistory (`mgfx_spectral_history.h`)

Store recent FFT frames in a circular buffer for spectrograms and waterfalls.
One producer thread pushes frames and one consumer thread reads them.
`pushFrame()` never waits or allocates. If the producer overtakes a bulk copy,
the copy restarts, so it never mixes generations. A pointer from `getFrame()`
survives later pushes, but a later read by the consumer can invalidate it.
Stop both threads before calling `clear()` or destroying the history.

```cpp
mgfx::SpectralHistory<512, 128> history;  // 512 bins, 128 frames

// Producer thread (audio or FFT)
history.pushFrame(magnitudes, numBins);

// Consumer thread (render)
const float* current = history.getFrame(0);    // most recent
const float* prev = history.getFrame(1);       // one frame back
history.copyToBuffer(linearBuffer);             // all frames, oldest→newest
```

`spectral3d_demo` uses this history. `spectrogram_demo` maintains its own ring buffer.

## Visualization Widgets (`mgfx_controls_meters.h`)

| Widget | Purpose | Data Input |
|--------|---------|------------|
| `VectorMeter` | Linear peak meter with clip indicator | `setValue(dB)` |
| `VectorPeakAvgMeter` | Peak + average with peak hold | `setValues(peak, avg)` |
| `VectorLEDMeter` | Segmented LED meter | `setValue(dB)` |
| `VectorScope` | Oscilloscope (waveform, XY, Lissajous) | `pushSamples()` / `pushSamplesStereo()` |
| `VectorSpectrum` | FFT spectrum analyzer (bars/line/filled) | `setSpectrum(magnitudesDB, count)` |
| `VectorDisplay` | Rolling time-series plot | `pushValue(dB)` |
| `VectorPlot` | Function/data plotter | `setPoints()` / `setFunction()` |

Call these methods on the widget owner thread. `VectorMeter::setValueFromAudio()`
and `VectorPeakAvgMeter::setValuesFromAudio()` store atomic values and are safe
on the audio thread, but do not mark the widget dirty. `pushSamples()`, `setSpectrum()` and `pushValue()`
take mutexes.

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

Install, replace or clear the callback from a control thread.
`setSampleCallback()` locks the SDL audio stream while replacing the callable.
A registration attempt from inside the running callback is ignored.
Preallocate the buffers the callback uses before playback.

## Which Path to Use

| Scenario | Recommended |
|----------|-------------|
| Widget-based meters/scopes/spectrum | Sender system |
| JavaScript visualization scripts | AudioDataBridge, one producer thread and script reads on the UI thread |
| Spectrogram / waterfall / 3D history | Push FFT frames into SpectralHistory, read on the render thread |
| Simple peak meter only | PeakSender and `setValue()` on the widget owner thread |
| Custom WebGPU rendering with FFT | Push FFT frames into SpectralHistory, read on the render thread |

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
