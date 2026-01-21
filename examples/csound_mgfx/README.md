# Csound + MGFX Audio-Visual Demo

Synchronized audio synthesis from Csound with JavaScript-driven visuals via MGFX.

## Features

- **Real-time preview**: Live audio playback with reactive visuals
- **Offline rendering**: Sample-accurate video production at any frame rate
- **JavaScript visuals**: Hot-reloadable Canvas2D-based visualizations
- **Audio data bridge**: Waveform and control channel data passed to JavaScript

## Requirements

- Csound 6.18+ installed via Homebrew: `brew install csound`
- ffmpeg for video rendering: `brew install ffmpeg`

## Usage

### Real-time Preview

```bash
# Use embedded demo composition and visualization
./build/release/csound_mgfx_demo

# Custom CSD and JavaScript
./build/release/csound_mgfx_demo --csd compositions/fm_beats.csd --script scripts/render.js
```

**Controls:**
- `Escape` - Quit
- `Ctrl+R` / `Cmd+R` - Hot reload JavaScript

### Offline Video Rendering

```bash
# Render 30 seconds at 60fps
./build/release/csound_mgfx_demo --video /tmp/output.mp4 --fps 60 --frames 1800

# Then mux the audio (printed after render completes)
ffmpeg -i /tmp/output.mp4 -i /tmp/csound_mgfx_audio.wav -c:v copy -c:a aac -shortest final.mp4
```

## Architecture

```
┌─────────────────────────────────────────────────────────────────────┐
│                    C++ Host (csound_mgfx_demo)                      │
│  ┌───────────────┐    ┌─────────────────┐    ┌──────────────────┐  │
│  │ CsoundEngine  │───▶│ AudioDataBridge │───▶│    JsContext     │  │
│  │ - performKsmps│    │ - waveform[]    │    │ - render.js      │  │
│  │ - channels    │    │ - custom[]      │    │ - Canvas2D API   │  │
│  └───────────────┘    └─────────────────┘    └──────────────────┘  │
└─────────────────────────────────────────────────────────────────────┘
```

### Data Flow

**Csound → JavaScript:**
- `audioData.getWaveform(0)` - Float32Array of audio samples (ksmps length)
- `audioData.getCustomData()` - Float32Array of control values:
  - `[0]` envelope - amplitude envelope (0-1)
  - `[1]` frequency - current frequency in Hz
  - `[2]` beat - beat trigger (1 on beat, 0 otherwise)

### Timing

| Mode | Audio | Video | Sync |
|------|-------|-------|------|
| Real-time | PortAudio @ 48kHz | VSync ~60Hz | Wall-clock |
| Offline | Accumulated to WAV | Frame-perfect | Sample-accurate |

**Offline timing math:**
- Sample rate: 48000 Hz
- ksmps: 50 samples per control period
- At 60fps: 800 samples/frame = 16 control periods/frame
- At 120fps: 400 samples/frame = 8 control periods/frame

## Files

```
examples/csound_mgfx/
├── main.cpp              # C++ host application
├── csound_engine.h       # Csound API wrapper (header)
├── csound_engine.cpp     # Csound API wrapper (implementation)
├── scripts/
│   └── render.js         # JavaScript visualization
├── compositions/
│   └── fm_beats.csd      # Demo Csound composition
└── README.md             # This file
```

## CsoundEngine API

```cpp
// Configuration
struct CsoundConfig {
    bool realTime = true;      // false for offline rendering
    std::string audioDevice;   // PortAudio device (optional)
};

// Main class
class CsoundEngine {
    bool load(const std::string& csdPath);
    bool loadFromString(const std::string& csdText);
    bool start();              // Start real-time audio thread
    void stop();               // Stop audio thread
    bool performKsmps();       // Render one control period (offline)

    const MYFLT* getOutputBuffer() const;
    MYFLT getControlChannel(const char* name) const;
    void setControlChannel(const char* name, MYFLT value);

    uint32_t sampleRate() const;   // 48000
    uint32_t ksmps() const;        // 50
    uint32_t numChannels() const;  // 2
    bool finished() const;
};
```

## Writing CSD Files

Control channels for visualization should be set in instruments:

```csound
instr MyInstrument
    kenv linen 0.8, 0.01, p3, 0.1

    ; ... synthesis code ...

    ; Export to JavaScript visualization
    chnset kenv, "envelope"
    chnset ifreq, "frequency"
endin

instr BeatTrigger
    ; Pulse on beat
    chnset 1, "beat"
endin
```

## Known Limitations

- Audio and video are rendered separately then muxed (two-pass for offline)
- Real-time mode uses Csound's PortAudio; visualization data is synchronized but not on RT thread
- CSD must use numeric instrument numbers for embedded strings (string names unreliable)
