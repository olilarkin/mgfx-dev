# MGFX Visualization Strategy

## Overview

This document outlines a strategy for implementing audio visualization capabilities in mgfx, inspired by the bluelab-plugins architecture, using WebGPU and Skia.

## Architecture Mapping: bluelab → mgfx

| bluelab Component | mgfx Equivalent | Implementation |
|-------------------|-----------------|----------------|
| GraphControl12 | `GraphView` | Custom class using Window + Canvas2D |
| GraphCurve5 | `Curve` | Path2D with Canvas2D rendering |
| GraphAxis2/FreqAxis/AmpAxis | `Axis` | Canvas2D text + Path2D tick marks |
| GraphCustomDrawer | Render callbacks + SkSL | Custom draw layers |
| BLSpectrogram4 | `SpectrogramData` | Ring buffer + WebGPU texture |
| SpectrogramDisplayScroll4 | `SpectrogramRenderer` | SkSL shader with GPU colormap |
| RayCaster2/LinesRender2 | `VolumeRenderer` | WebGPU + Offscreen3DTexture |
| NanoVG rendering | Canvas2D | Already available |
| FBO buffering | Offscreen3DTexture | Already available |

## Proposed Module Structure

```
src/
  mgfx_viz.h              # Convenience header for all visualization
  mgfx_graph.h/.cpp       # Graph container and curve system
  mgfx_axis.h/.cpp        # Axis rendering (linear, log, frequency, time)
  mgfx_spectrogram.h/.cpp # Spectrogram data and rendering
  mgfx_colormap.h/.cpp    # GPU-accelerated colormaps
  mgfx_meter.h/.cpp       # Level meters and peak indicators
  mgfx_scope.h/.cpp       # Oscilloscope/waveform display
  mgfx_3d.h/.cpp          # 3D visualization helpers
```

---

## Phase 1: Graph Foundation

### 1.1 GraphView Class

Core container for 2D visualizations, managing curves, axes, and custom draw layers.

```cpp
namespace mgfx::viz {

class GraphView {
public:
    struct Config {
        float marginLeft = 60.f;
        float marginRight = 20.f;
        float marginTop = 20.f;
        float marginBottom = 40.f;
        SkColor backgroundColor = SK_ColorBLACK;
        bool antialiased = true;
    };

    explicit GraphView(Config config = {});

    // Coordinate system
    void setXRange(float min, float max);
    void setYRange(float min, float max);
    void setLogX(bool enabled);  // Logarithmic X axis
    void setLogY(bool enabled);  // Logarithmic Y axis

    // Components
    void addCurve(std::shared_ptr<Curve> curve);
    void removeCurve(Curve* curve);
    void setXAxis(std::unique_ptr<Axis> axis);
    void setYAxis(std::unique_ptr<Axis> axis);
    void addDrawLayer(std::shared_ptr<DrawLayer> layer);

    // Coordinate transforms (data ↔ screen)
    SkPoint dataToScreen(float x, float y) const;
    std::pair<float, float> screenToData(float sx, float sy) const;

    // Rendering
    void draw(Canvas2D& canvas, const SkRect& bounds);

    // Interaction
    bool onEvent(const Event& event);

private:
    Config mConfig;
    SkRect mBounds;           // Total bounds
    SkRect mPlotArea;         // Inner plot area (excluding margins)
    float mXMin = 0, mXMax = 1;
    float mYMin = 0, mYMax = 1;
    bool mLogX = false, mLogY = false;

    std::vector<std::shared_ptr<Curve>> mCurves;
    std::unique_ptr<Axis> mXAxis, mYAxis;
    std::vector<std::shared_ptr<DrawLayer>> mDrawLayers;
};

} // namespace mgfx::viz
```

### 1.2 Curve Class

Efficient curve rendering with fill support.

```cpp
namespace mgfx::viz {

class Curve {
public:
    enum class InterpolationMode {
        Linear,      // Connect points with lines
        Step,        // Step function (good for FFT bins)
        Smooth       // Catmull-Rom spline
    };

    struct Style {
        SkColor lineColor = SK_ColorWHITE;
        float lineWidth = 1.5f;
        SkColor fillColor = 0x40FFFFFF;  // Transparent white
        bool fillToBottom = false;
        bool fillToZero = false;
        InterpolationMode interpolation = InterpolationMode::Linear;
    };

    explicit Curve(Style style = {});

    // Data input (normalized 0-1 or raw values)
    void setValues(std::span<const float> yValues);  // Uniform X spacing
    void setPoints(std::span<const SkPoint> points); // Explicit X,Y
    void setRingBuffer(const float* data, size_t size, size_t head);

    // Style
    void setStyle(Style style);
    Style& style() { return mStyle; }

    // Rendering (called by GraphView)
    void draw(Canvas2D& canvas, const GraphView& graph);

private:
    Style mStyle;
    std::vector<float> mYValues;
    std::vector<SkPoint> mPoints;
    const float* mRingData = nullptr;
    size_t mRingSize = 0, mRingHead = 0;
    Path2D mPath;
    Path2D mFillPath;

    void buildPath(const GraphView& graph);
};

} // namespace mgfx::viz
```

### 1.3 Axis Classes

```cpp
namespace mgfx::viz {

class Axis {
public:
    enum class Orientation { Horizontal, Vertical };
    enum class Position { Start, End };  // Left/Bottom vs Right/Top

    struct Style {
        SkColor lineColor = 0xFFAAAAAA;
        SkColor labelColor = 0xFFCCCCCC;
        SkColor gridColor = 0x30FFFFFF;
        float lineWidth = 1.f;
        float tickLength = 5.f;
        float fontSize = 12.f;
        bool showGrid = true;
    };

    Axis(Orientation orientation, Position position, Style style = {});

    // Label formatting
    using LabelFormatter = std::function<std::string(float value)>;
    void setLabelFormatter(LabelFormatter formatter);

    // Tick generation
    void setTickValues(std::vector<float> values);      // Manual ticks
    void setAutoTicks(int targetCount = 5);             // Auto-generate

    void draw(Canvas2D& canvas, const GraphView& graph);

protected:
    Orientation mOrientation;
    Position mPosition;
    Style mStyle;
    LabelFormatter mFormatter;
    std::vector<float> mTickValues;
    bool mAutoTicks = true;
    int mTargetTickCount = 5;
};

// Specialized axes
class FrequencyAxis : public Axis {
public:
    FrequencyAxis(float minFreq, float maxFreq, int sampleRate);
    // Auto-formats as "20", "100", "1k", "10k" Hz
};

class DecibelAxis : public Axis {
public:
    DecibelAxis(float minDb = -96.f, float maxDb = 0.f);
    // Auto-formats as "-60 dB", "-40 dB", etc.
};

class TimeAxis : public Axis {
public:
    TimeAxis(float duration);
    void setTransportPosition(float seconds);  // For playback sync
};

} // namespace mgfx::viz
```

### 1.4 DrawLayer Interface

Extensible custom drawing system (equivalent to GraphCustomDrawer).

```cpp
namespace mgfx::viz {

class DrawLayer {
public:
    virtual ~DrawLayer() = default;

    enum class Phase { Background, BelowCurves, AboveCurves, Foreground };

    virtual Phase phase() const { return Phase::BelowCurves; }

    // Called by GraphView during rendering
    virtual void draw(Canvas2D& canvas, const GraphView& graph) = 0;

    // Optional: handle events
    virtual bool onEvent(const Event& event, const GraphView& graph) { return false; }
};

// Example: Crosshair cursor
class CrosshairLayer : public DrawLayer {
public:
    Phase phase() const override { return Phase::Foreground; }
    void draw(Canvas2D& canvas, const GraphView& graph) override;
    bool onEvent(const Event& event, const GraphView& graph) override;
private:
    std::optional<SkPoint> mCursorPos;
};

// Example: Frequency/amplitude readout
class ReadoutLayer : public DrawLayer {
public:
    void draw(Canvas2D& canvas, const GraphView& graph) override;
    bool onEvent(const Event& event, const GraphView& graph) override;
    // Shows "1234.5 Hz, -12.3 dB" at cursor position
};

} // namespace mgfx::viz
```

---

## Phase 2: Spectrogram Visualization

### 2.1 Colormap System (GPU-Accelerated)

```cpp
namespace mgfx::viz {

enum class ColormapPreset {
    Viridis,    // Perceptually uniform, colorblind-safe
    Magma,      // Dark purple → yellow
    Inferno,    // Black → yellow
    Plasma,     // Blue → yellow
    Turbo,      // Rainbow (improved jet)
    Grayscale,  // Black → white
    Fire,       // Black → red → yellow → white
    Ocean,      // Deep blue gradient
    Spectrum,   // Audio-style rainbow
    Dawn,       // bluelab-style
    Custom      // User-defined
};

class Colormap {
public:
    static Colormap fromPreset(ColormapPreset preset);
    static Colormap fromGradient(std::vector<std::pair<float, SkColor>> stops);

    // CPU lookup (for legends, UI)
    SkColor sample(float t) const;  // t in [0, 1]

    // GPU texture (for shaders)
    sk_sp<SkImage> asTexture(int width = 256) const;

    // SkSL shader string for GPU colormap
    static std::string skslFunction();  // Returns GLSL-compatible function

private:
    std::vector<std::pair<float, SkColor>> mStops;
    mutable sk_sp<SkImage> mTexture;
};

} // namespace mgfx::viz
```

**SkSL Colormap Shader:**

```glsl
// Built-in colormap function (compiled into spectrogram shader)
uniform shader colormap;  // 1D texture

vec4 applyColormap(float value) {
    return colormap.eval(vec2(clamp(value, 0.0, 1.0), 0.5));
}

// Alternative: procedural Viridis
vec3 viridis(float t) {
    const vec3 c0 = vec3(0.2777, 0.0054, 0.3340);
    const vec3 c1 = vec3(0.1050, 0.6387, 0.7245);
    const vec3 c2 = vec3(-0.3308, 1.0154, -1.2686);
    const vec3 c3 = vec3(6.2276, -11.3990, 11.5028);
    const vec3 c4 = vec3(-11.6072, 17.5578, -18.0040);
    const vec3 c5 = vec3(10.0, -9.4665, 6.2541);
    return c0 + t*(c1 + t*(c2 + t*(c3 + t*(c4 + t*c5))));
}
```

### 2.2 SpectrogramData

Efficient ring buffer for spectrogram data.

```cpp
namespace mgfx::viz {

class SpectrogramData {
public:
    struct Config {
        int numBins = 1024;       // Frequency bins (FFT size / 2)
        int numFrames = 512;      // Time frames (scrolling history)
        float dbMin = -90.f;
        float dbMax = 0.f;
    };

    explicit SpectrogramData(Config config);

    // Add new spectrum line (called from audio thread)
    // Values should be in dB or linear magnitude
    void addLine(std::span<const float> magnitudes);

    // GPU access
    void uploadToTexture(WGPUDevice device, WGPUQueue queue);
    WGPUTexture texture() const { return mTexture; }
    sk_sp<SkImage> asSkImage() const;  // For Skia rendering

    // Scroll state
    int currentFrame() const { return mHead; }
    float scrollOffset() const;  // Fractional frame for smooth scrolling

private:
    Config mConfig;
    std::vector<float> mData;  // numBins x numFrames ring buffer
    std::atomic<int> mHead{0};
    WGPUTexture mTexture = nullptr;
    WGPUTextureView mTextureView = nullptr;
    bool mDirty = true;
};

} // namespace mgfx::viz
```

### 2.3 SpectrogramRenderer

GPU-accelerated spectrogram display with SkSL.

```cpp
namespace mgfx::viz {

class SpectrogramRenderer : public DrawLayer {
public:
    struct Config {
        ColormapPreset colormap = ColormapPreset::Viridis;
        bool logFrequency = true;    // Log frequency scale
        bool scrollSmooth = true;    // Subpixel scroll interpolation
        float scrollSpeed = 1.f;     // Pixels per frame
    };

    SpectrogramRenderer(std::shared_ptr<SpectrogramData> data, Config config = {});

    void setColormap(ColormapPreset preset);
    void setColormap(Colormap colormap);

    Phase phase() const override { return Phase::Background; }
    void draw(Canvas2D& canvas, const GraphView& graph) override;

private:
    std::shared_ptr<SpectrogramData> mData;
    Config mConfig;
    Colormap mColormap;
    RuntimeShader mShader;

    void compileShader();
};

} // namespace mgfx::viz
```

**Spectrogram SkSL Shader:**

```glsl
uniform shader spectrogramTex;   // Spectrogram data (R channel = magnitude)
uniform shader colormapTex;      // Colormap lookup
uniform float2 iResolution;
uniform float scrollOffset;      // 0-1, current scroll position
uniform float numFrames;         // Total frames in buffer
uniform float logFreq;           // 0 = linear, 1 = logarithmic
uniform float minFreq;           // Min frequency (for log scale)
uniform float maxFreq;           // Max frequency (for log scale)

vec4 main(vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution;

    // Time axis (horizontal) with scroll
    float timeU = fract(uv.x + scrollOffset);

    // Frequency axis (vertical) - apply log scale if enabled
    float freqV = uv.y;
    if (logFreq > 0.5) {
        float freqRange = log2(maxFreq / minFreq);
        freqV = (pow(2.0, uv.y * freqRange) * minFreq - minFreq) / (maxFreq - minFreq);
    }

    // Sample spectrogram
    float mag = spectrogramTex.eval(vec2(timeU, freqV)).r;

    // Apply colormap
    vec4 color = colormapTex.eval(vec2(mag, 0.5));

    return color;
}
```

---

## Phase 3: 3D Visualization

### 3.1 3D Scene Helpers

```cpp
namespace mgfx::viz {

class View3D {
public:
    View3D(int width, int height, bool msaa = true, bool depthBuffer = true);

    // Camera control
    void setOrbitCamera(float azimuth, float elevation, float distance);
    void setPerspective(float fovDegrees, float near, float far);
    void setOrthographic(float width, float near, float far);

    // Interactive camera (mouse drag to rotate, scroll to zoom)
    void enableOrbitControl(bool enabled);
    bool onEvent(const Event& event);

    // Rendering
    void begin();  // Start render pass
    WGPURenderPassEncoder encoder() const;
    void end();    // Finish and resolve MSAA

    // Result (composite into 2D)
    sk_sp<SkImage> asImage() const;

    // Matrices (for custom shaders)
    glm::mat4 viewMatrix() const;
    glm::mat4 projectionMatrix() const;
    glm::mat4 viewProjection() const;

private:
    Offscreen3DTexture mTexture;
    Camera mCamera;
    OrbitController mController;
};

} // namespace mgfx::viz
```

### 3.2 3D Primitives

```cpp
namespace mgfx::viz {

// Immediate-mode 3D rendering (batched)
class Draw3D {
public:
    explicit Draw3D(WGPUDevice device);

    // Primitives
    void line(glm::vec3 a, glm::vec3 b, SkColor color);
    void lines(std::span<const glm::vec3> points, SkColor color);
    void lineStrip(std::span<const glm::vec3> points, SkColor color);

    void point(glm::vec3 pos, float size, SkColor color);
    void points(std::span<const glm::vec3> positions, float size, SkColor color);

    void triangle(glm::vec3 a, glm::vec3 b, glm::vec3 c, SkColor color);
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, SkColor color);

    // Higher-level
    void axis(glm::vec3 origin, float length);  // RGB = XYZ
    void grid(glm::vec3 origin, glm::vec3 xAxis, glm::vec3 yAxis,
              int xDivisions, int yDivisions, SkColor color);
    void box(glm::vec3 min, glm::vec3 max, SkColor color, bool wireframe = true);

    // Execute
    void flush(WGPURenderPassEncoder encoder, const glm::mat4& viewProj);

private:
    struct Vertex { glm::vec3 pos; uint32_t color; };
    std::vector<Vertex> mLines;
    std::vector<Vertex> mPoints;
    std::vector<Vertex> mTriangles;
    // GPU resources
};

} // namespace mgfx::viz
```

### 3.3 3D Spectrogram (Waterfall)

```cpp
namespace mgfx::viz {

class WaterfallRenderer {
public:
    WaterfallRenderer(std::shared_ptr<SpectrogramData> data, WGPUDevice device);

    void setColormap(Colormap colormap);
    void setHeightScale(float scale);  // Z-axis scaling

    void draw(View3D& view);

private:
    std::shared_ptr<SpectrogramData> mData;
    Colormap mColormap;
    float mHeightScale = 1.f;
    // WebGPU mesh resources
};

} // namespace mgfx::viz
```

### 3.4 Volume Rendering (for SAS-style visualization)

```cpp
namespace mgfx::viz {

class VolumeData {
public:
    VolumeData(int width, int height, int depth);

    void setVoxel(int x, int y, int z, float value);
    void uploadToTexture(WGPUDevice device, WGPUQueue queue);
    WGPUTexture texture3D() const { return mTexture; }

private:
    std::vector<float> mData;
    int mWidth, mHeight, mDepth;
    WGPUTexture mTexture = nullptr;
};

class VolumeRenderer {
public:
    VolumeRenderer(std::shared_ptr<VolumeData> data, WGPUDevice device);

    void setTransferFunction(Colormap colormap, float opacity);
    void setRaySteps(int steps);  // Quality vs performance

    void draw(View3D& view);

private:
    // Ray marching compute shader
};

} // namespace mgfx::viz
```

---

## Phase 4: Audio Integration

### 4.1 Thread-Safe Data Transfer

```cpp
namespace mgfx::viz {

// Lock-free SPSC ring buffer for audio → UI
template<typename T>
class AudioRingBuffer {
public:
    explicit AudioRingBuffer(size_t capacity);

    // Producer (audio thread)
    bool tryPush(const T& item);
    bool tryPushBatch(std::span<const T> items);

    // Consumer (UI thread)
    bool tryPop(T& item);
    size_t popBatch(std::span<T> output);

    size_t available() const;

private:
    std::vector<T> mBuffer;
    std::atomic<size_t> mHead{0};
    std::atomic<size_t> mTail{0};
};

// Convenience: spectrum frame
struct SpectrumFrame {
    std::vector<float> magnitudes;  // dB values
    std::vector<float> phases;      // Optional
    double timestamp;               // Sample position
};

} // namespace mgfx::viz
```

### 4.2 FFT Integration Example

```cpp
// Example integration with external FFT library
class SpectrumAnalyzer {
public:
    SpectrumAnalyzer(int fftSize, int sampleRate);

    // Called from audio thread
    void process(std::span<const float> samples);

    // Poll from UI thread
    std::shared_ptr<mgfx::viz::SpectrogramData> spectrogramData() const;
    const mgfx::viz::Curve& spectrumCurve() const;

private:
    mgfx::viz::AudioRingBuffer<mgfx::viz::SpectrumFrame> mFrameQueue;
    // FFT implementation (pffft, KissFFT, etc.)
};
```

---

## Phase 5: Interactive Controls

### 5.1 Measurement Tools

```cpp
namespace mgfx::viz {

// Interactive frequency/amplitude measurement
class SpectroMeter : public DrawLayer {
public:
    SpectroMeter(std::shared_ptr<SpectrogramData> data);

    void draw(Canvas2D& canvas, const GraphView& graph) override;
    bool onEvent(const Event& event, const GraphView& graph) override;

    // Current measurement
    std::optional<float> frequency() const;
    std::optional<float> amplitude() const;
    std::optional<double> time() const;

    // Callbacks
    using MeasurementCallback = std::function<void(float freq, float amp, double time)>;
    void onMeasure(MeasurementCallback callback);

private:
    std::optional<SkPoint> mCursorPos;
    MeasurementCallback mCallback;
};

} // namespace mgfx::viz
```

### 5.2 Pan/Zoom Control

```cpp
namespace mgfx::viz {

class PanZoomControl : public DrawLayer {
public:
    PanZoomControl();

    // Limits
    void setXLimits(float min, float max);
    void setYLimits(float min, float max);
    void setZoomLimits(float minZoom, float maxZoom);

    // Current view
    SkRect visibleRange() const;
    void setVisibleRange(SkRect range);
    void resetView();

    bool onEvent(const Event& event, const GraphView& graph) override;

private:
    SkRect mLimits;
    SkRect mVisible;
    float mZoomSpeed = 0.1f;
};

} // namespace mgfx::viz
```

---

## Implementation Priority

### Milestone 1: Basic Graphing (Week 1-2)
- [ ] GraphView with coordinate transforms
- [ ] Curve with linear interpolation
- [ ] Basic Axis (linear scale, tick marks, labels)
- [ ] Simple example: audio waveform display

### Milestone 2: Spectrum Analysis (Week 2-3)
- [ ] Colormap system with GPU texture
- [ ] SpectrogramData ring buffer
- [ ] SpectrogramRenderer with SkSL shader
- [ ] FrequencyAxis (log scale)
- [ ] DecibelAxis
- [ ] Example: real-time spectrum analyzer

### Milestone 3: Interactive Features (Week 3-4)
- [ ] CrosshairLayer with readout
- [ ] PanZoomControl
- [ ] SpectroMeter tool
- [ ] Example: interactive spectrogram viewer

### Milestone 4: 3D Visualization (Week 4-5)
- [ ] View3D with orbit camera
- [ ] Draw3D immediate-mode primitives
- [ ] WaterfallRenderer
- [ ] Example: 3D spectrogram waterfall

### Milestone 5: Advanced (Week 5+)
- [ ] VolumeRenderer (ray marching)
- [ ] Additional colormaps
- [ ] Export utilities (PNG, SVG)
- [ ] Performance profiling and optimization

---

## Key Design Decisions

### 1. GPU-First Rendering
All visualization uses GPU acceleration via WebGPU/Skia Graphite. CPU fallbacks are not provided, ensuring consistent performance.

### 2. Composable Architecture
Components (Curves, Axes, DrawLayers) can be freely combined. No hard-coded visualization types.

### 3. Thread Safety
Audio→UI communication uses lock-free data structures. UI components never block the audio thread.

### 4. SkSL for Custom Effects
Complex visualizations (spectrograms, colormaps) use SkSL shaders for maximum GPU utilization.

### 5. Skia for 2D, WebGPU for 3D
2D visualizations use Canvas2D (Skia). 3D uses direct WebGPU with Offscreen3DTexture for composition.

### 6. Minimal Dependencies
Visualization module depends only on mgfx core. FFT and audio processing are external.

---

## Example Usage

```cpp
#include <mgfx/mgfx.h>
#include <mgfx/mgfx_viz.h>

class SpectrumAnalyzerDemo {
public:
    void setup(mgfx::Context& ctx) {
        auto* window = ctx.createWindow({.title = "Spectrum Analyzer"});

        // Create graph
        mGraph = std::make_unique<mgfx::viz::GraphView>();
        mGraph->setXRange(20.f, 20000.f);
        mGraph->setYRange(-96.f, 0.f);
        mGraph->setLogX(true);

        // Add axes
        mGraph->setXAxis(std::make_unique<mgfx::viz::FrequencyAxis>(20.f, 20000.f, 48000));
        mGraph->setYAxis(std::make_unique<mgfx::viz::DecibelAxis>(-96.f, 0.f));

        // Add spectrum curve
        mCurve = std::make_shared<mgfx::viz::Curve>();
        mCurve->style().lineColor = 0xFF00FF00;
        mCurve->style().fillToBottom = true;
        mCurve->style().fillColor = 0x4000FF00;
        mGraph->addCurve(mCurve);

        // Add spectrogram background
        mSpectrogramData = std::make_shared<mgfx::viz::SpectrogramData>(
            {.numBins = 1024, .numFrames = 256});
        mSpectrogramRenderer = std::make_shared<mgfx::viz::SpectrogramRenderer>(
            mSpectrogramData, {.colormap = mgfx::viz::ColormapPreset::Viridis});
        mGraph->addDrawLayer(mSpectrogramRenderer);

        // Add measurement tool
        mGraph->addDrawLayer(std::make_shared<mgfx::viz::CrosshairLayer>());

        window->setRenderCallback([this](SkCanvas* canvas) {
            Canvas2D ctx(canvas);
            mGraph->draw(ctx, SkRect::MakeWH(canvas->imageInfo().width(),
                                              canvas->imageInfo().height()));
        });
    }

    // Called from audio thread
    void processSpectrum(std::span<const float> magnitudesDb) {
        mSpectrogramData->addLine(magnitudesDb);
        mCurve->setValues(magnitudesDb);
    }

private:
    std::unique_ptr<mgfx::viz::GraphView> mGraph;
    std::shared_ptr<mgfx::viz::Curve> mCurve;
    std::shared_ptr<mgfx::viz::SpectrogramData> mSpectrogramData;
    std::shared_ptr<mgfx::viz::SpectrogramRenderer> mSpectrogramRenderer;
};
```

---

## Performance Considerations

| Component | Strategy |
|-----------|----------|
| Curve rendering | Path caching, dirty flag optimization |
| Spectrogram | GPU texture updates, ring buffer |
| Colormap | 1D texture lookup (single sample per pixel) |
| 3D rendering | Offscreen MSAA, depth buffer |
| Text labels | Skia paragraph caching |
| Scrolling | GPU-based scroll offset (no CPU data movement) |

---

## Comparison with bluelab-plugins

| Feature | bluelab | mgfx-viz |
|---------|---------|----------|
| 2D rendering | NanoVG (OpenGL) | Canvas2D (Skia/WebGPU) |
| 3D rendering | Custom OpenGL | WebGPU + Offscreen3DTexture |
| Colormap | GLSL + CPU | SkSL (fully GPU) |
| Threading | Lock-free queues | Lock-free + postUpdate() |
| Cross-platform | macOS/Windows | macOS/Windows/Linux/Web |
| Plugin support | IPlug2 | Native view attachment |
| Axis system | Custom | Modular, extensible |
| Shader language | GLSL | SkSL (portable) |

---

## Next Steps

1. Review and approve this strategy
2. Create implementation branch
3. Start with Milestone 1 (basic graphing)
4. Iterate based on real-world plugin requirements
