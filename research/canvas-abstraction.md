# Canvas Abstraction Implementation Plan for MGFX

## Overview

A three-layer architecture for implementing a Canvas 2D API with JavaScript bindings:

```
┌─────────────────────────────────────────────────────────┐
│  JavaScript (class-based API)                           │
│  ctx.fillRect(10, 20, 100, 50)                         │
│  let path = new Path2D(); path.moveTo(0,0);            │
└─────────────────────────────────────────────────────────┘
                          ↓
┌─────────────────────────────────────────────────────────┐
│  JS Binding Layer (CHOC + finalizers)                   │
│  - Registers classes with GC finalizers                 │
│  - Handles argument conversion                          │
│  - Manages C++ object lifecycle                         │
└─────────────────────────────────────────────────────────┘
                          ↓
┌─────────────────────────────────────────────────────────┐
│  C++ Canvas Abstraction (pure C++, no JS dependency)    │
│  - mgfx::Canvas wraps Skia                             │
│  - mgfx::Path2D, CanvasGradient, etc.                  │
│  - Can be used directly from C++ or via bindings       │
└─────────────────────────────────────────────────────────┘
                          ↓
┌─────────────────────────────────────────────────────────┐
│  Skia / Skia-Graphite                                   │
└─────────────────────────────────────────────────────────┘
```

---

## Part 1: Extend CHOC with Finalizer Support

QuickJS supports classes with GC finalizers, but CHOC doesn't expose this. We'll add it.

### QuickJS Class System

```cpp
// How QuickJS classes work:
JSClassDef class_def = {
    .class_name = "Path2D",
    .finalizer = [](JSRuntime* rt, JSValue val) {
        auto* ptr = static_cast<Path2D*>(JS_GetOpaque(val, class_id));
        delete ptr;  // Called when JS GC collects the object
    }
};
JS_NewClass(runtime, class_id, &class_def);
```

### Proposed CHOC Extension

**New file:** `modules/choc/choc/javascript/choc_javascript_Classes.h`

```cpp
namespace choc::javascript
{

/// A destructor callback for custom classes
using ClassDestructor = std::function<void(void* instance)>;

/// Describes a custom JavaScript class
struct ClassDefinition
{
    std::string name;                    // "Path2D"
    ClassDestructor destructor;          // Called on GC
    std::vector<std::pair<std::string, NativeFunction>> methods;  // Instance methods
};

/// Extended context with class support (extends base Context)
class ContextWithClasses : public Context
{
public:
    /// Register a custom class that will be garbage collected
    void registerClass (const ClassDefinition& classDef);

    /// Create an instance of a registered class
    /// Returns the JS object and stores the C++ pointer for later retrieval
    template <typename T, typename... Args>
    choc::value::Value createInstance (const std::string& className, Args&&... args);

    /// Get the C++ instance from a JS value (for method implementations)
    template <typename T>
    T* getInstance (const choc::value::ValueView& jsObject);
};

} // namespace choc::javascript
```

### Implementation Strategy

Add to `choc_javascript_QuickJS.h`:

```cpp
struct QuickJSContext : public Context::Pimpl
{
    // Existing members...

    // New: class registry
    struct RegisteredClass {
        JSClassID classId;
        ClassDestructor destructor;
        std::string name;
    };
    std::unordered_map<std::string, RegisteredClass> registeredClasses;

    void registerClass (const ClassDefinition& def)
    {
        RegisteredClass rc;
        JS_NewClassID (&rc.classId);
        rc.destructor = def.destructor;
        rc.name = def.name;

        JSClassDef jsDef = {};
        jsDef.class_name = def.name.c_str();
        jsDef.finalizer = classGCCallback;  // Static callback

        JS_NewClass (runtime, rc.classId, &jsDef);

        // Create constructor and prototype with methods...
        // Register as global: globalThis.Path2D = constructor

        registeredClasses[def.name] = rc;
    }

    static void classGCCallback (JSRuntime* rt, JSValue val)
    {
        // Retrieve class info and call destructor
        auto* instance = JS_GetOpaque (val, /* class_id */);
        // Call the registered destructor
    }
};
```

---

## Part 2: C++ Canvas Abstraction

Pure C++ layer wrapping Skia, independent of JavaScript.

### Files

- `include/mgfx/mgfx_canvas.h` - Public API
- `src/canvas/mgfx_canvas.cpp` - Implementation

### Core Classes

```cpp
namespace mgfx {

//==============================================================================
// Forward declarations
class Path2D;
class CanvasGradient;
class CanvasPattern;
class ImageData;

//==============================================================================
struct TextMetrics {
    float width;
    float actualBoundingBoxLeft;
    float actualBoundingBoxRight;
    float actualBoundingBoxAscent;
    float actualBoundingBoxDescent;
};

//==============================================================================
class Canvas {
public:
    explicit Canvas (SkCanvas* skCanvas);

    // State stack
    void save();
    void restore();

    // Transforms
    void translate (float x, float y);
    void rotate (float radians);
    void scale (float x, float y);
    void transform (float a, float b, float c, float d, float e, float f);
    void setTransform (float a, float b, float c, float d, float e, float f);
    void resetTransform();
    std::array<float, 6> getTransform() const;

    // Current path
    void beginPath();
    void closePath();
    void moveTo (float x, float y);
    void lineTo (float x, float y);
    void bezierCurveTo (float cp1x, float cp1y, float cp2x, float cp2y, float x, float y);
    void quadraticCurveTo (float cpx, float cpy, float x, float y);
    void arc (float x, float y, float radius, float startAngle, float endAngle, bool ccw = false);
    void arcTo (float x1, float y1, float x2, float y2, float radius);
    void ellipse (float x, float y, float rx, float ry, float rotation,
                  float startAngle, float endAngle, bool ccw = false);
    void rect (float x, float y, float w, float h);

    // Path drawing
    void fill (Path2D* path = nullptr);
    void stroke (Path2D* path = nullptr);
    void clip (Path2D* path = nullptr);

    // Rectangles
    void fillRect (float x, float y, float w, float h);
    void strokeRect (float x, float y, float w, float h);
    void clearRect (float x, float y, float w, float h);

    // Text
    void fillText (std::string_view text, float x, float y, std::optional<float> maxWidth = {});
    void strokeText (std::string_view text, float x, float y, std::optional<float> maxWidth = {});
    TextMetrics measureText (std::string_view text);

    // Fill/stroke style
    void setFillColor (float r, float g, float b, float a = 1.0f);
    void setFillGradient (CanvasGradient* gradient);
    void setFillPattern (CanvasPattern* pattern);
    void setStrokeColor (float r, float g, float b, float a = 1.0f);
    void setStrokeGradient (CanvasGradient* gradient);
    void setStrokePattern (CanvasPattern* pattern);

    // Line style
    void setLineWidth (float width);
    void setLineCap (std::string_view cap);    // "butt", "round", "square"
    void setLineJoin (std::string_view join);  // "miter", "round", "bevel"
    void setMiterLimit (float limit);
    void setLineDash (const std::vector<float>& segments);
    void setLineDashOffset (float offset);

    // Text style
    void setFont (std::string_view font);  // CSS font string
    void setTextAlign (std::string_view align);     // "left", "center", "right"
    void setTextBaseline (std::string_view baseline); // "top", "middle", "alphabetic", "bottom"

    // Compositing
    void setGlobalAlpha (float alpha);
    void setGlobalCompositeOperation (std::string_view op);

private:
    struct State {
        SkPaint fillPaint;
        SkPaint strokePaint;
        SkFont font;
        float globalAlpha = 1.0f;
        SkBlendMode compositeOp = SkBlendMode::kSrcOver;
        std::vector<float> lineDash;
        float lineDashOffset = 0.0f;
        std::string textAlign = "left";
        std::string textBaseline = "alphabetic";
    };

    SkCanvas* skCanvas_;
    SkPath currentPath_;
    State state_;
    std::vector<State> stateStack_;
};

//==============================================================================
class Path2D {
public:
    Path2D() = default;
    explicit Path2D (std::string_view svgPath);
    Path2D (const Path2D& other);

    void closePath();
    void moveTo (float x, float y);
    void lineTo (float x, float y);
    void bezierCurveTo (float cp1x, float cp1y, float cp2x, float cp2y, float x, float y);
    void quadraticCurveTo (float cpx, float cpy, float x, float y);
    void arc (float x, float y, float radius, float startAngle, float endAngle, bool ccw = false);
    void arcTo (float x1, float y1, float x2, float y2, float radius);
    void ellipse (float x, float y, float rx, float ry, float rotation,
                  float startAngle, float endAngle, bool ccw = false);
    void rect (float x, float y, float w, float h);
    void addPath (const Path2D& path);

    const SkPath& skPath() const { return path_; }

private:
    SkPath path_;
};

//==============================================================================
class CanvasGradient {
public:
    static std::unique_ptr<CanvasGradient> createLinear (float x0, float y0, float x1, float y1);
    static std::unique_ptr<CanvasGradient> createRadial (float x0, float y0, float r0,
                                                          float x1, float y1, float r1);

    void addColorStop (float offset, float r, float g, float b, float a = 1.0f);

    sk_sp<SkShader> getShader();

private:
    enum Type { Linear, Radial };
    Type type_;
    std::vector<float> params_;
    std::vector<SkColor> colors_;
    std::vector<float> positions_;
    sk_sp<SkShader> cachedShader_;
};

} // namespace mgfx
```

---

## Part 3: JavaScript Bindings

Connect C++ canvas to JavaScript using CHOC with finalizer extension.

### Files

- `src/mgfx_canvas_js.h` - Binding layer
- `src/mgfx_canvas_js.cpp` - Implementation

### Binding Implementation

```cpp
namespace mgfx::js {

class CanvasBindings {
public:
    CanvasBindings (choc::javascript::Context& ctx)
        : jsContext (ctx)
    {
        registerClasses();
    }

private:
    void registerClasses()
    {
        // Register Path2D class with GC destructor
        jsContext.registerClass ({
            .name = "Path2D",
            .destructor = [] (void* ptr) { delete static_cast<Path2D*>(ptr); },
            .methods = {
                { "moveTo", [] (ArgumentList args) {
                    auto* path = getInstance<Path2D>(args);
                    path->moveTo (args.get<float>(0), args.get<float>(1));
                    return choc::value::Value();
                }},
                { "lineTo", [] (ArgumentList args) {
                    auto* path = getInstance<Path2D>(args);
                    path->lineTo (args.get<float>(0), args.get<float>(1));
                    return choc::value::Value();
                }},
                // ... more methods
            }
        });

        // Register CanvasGradient
        jsContext.registerClass ({
            .name = "CanvasGradient",
            .destructor = [] (void* ptr) { delete static_cast<CanvasGradient*>(ptr); },
            .methods = {
                { "addColorStop", /* ... */ }
            }
        });

        // Register CanvasRenderingContext2D
        jsContext.registerClass ({
            .name = "CanvasRenderingContext2D",
            .destructor = [] (void* ptr) { delete static_cast<Canvas*>(ptr); },
            .methods = {
                { "fillRect", [] (ArgumentList args) {
                    auto* ctx = getInstance<Canvas>(args);
                    ctx->fillRect (args.get<float>(0), args.get<float>(1),
                                   args.get<float>(2), args.get<float>(3));
                    return choc::value::Value();
                }},
                { "save", /* ... */ },
                { "restore", /* ... */ },
                // ... all Canvas methods
            }
        });
    }

    choc::javascript::Context& jsContext;
};

} // namespace mgfx::js
```

### JavaScript Usage

```javascript
// Natural Canvas 2D API - automatic GC cleanup!
let ctx = new CanvasRenderingContext2D(surface);

ctx.fillStyle = '#ff0000';
ctx.fillRect(10, 20, 100, 50);

let path = new Path2D();
path.moveTo(0, 0);
path.lineTo(100, 100);
path.closePath();

ctx.strokeStyle = '#0000ff';
ctx.stroke(path);

let gradient = ctx.createLinearGradient(0, 0, 100, 0);
gradient.addColorStop(0, '#ff0000');
gradient.addColorStop(1, '#0000ff');
ctx.fillStyle = gradient;
ctx.fillRect(0, 0, 100, 100);

// No cleanup needed - GC handles everything!
```

---

## Implementation Order

### Phase 1: CHOC Extension
1. Study QuickJS class/finalizer system in detail
2. Design minimal API extension for CHOC:
   - `registerClass()` with finalizer support
   - `createSharedArrayBuffer()` for external memory
3. Implement and test with simple examples
4. Consider contributing upstream to Tracktion/choc

### Phase 2: C++ Canvas Core
1. Implement `Path2D` (simplest, self-contained)
2. Implement `Canvas` core methods:
   - State save/restore
   - Transforms
   - Path building
   - fill/stroke/clip
3. Add `CanvasGradient`
4. Add text rendering
5. Test C++ API standalone (no JS)

### Phase 3: JavaScript Bindings
1. Register Path2D class with GC finalizer
2. Register Canvas class
3. Register CanvasGradient class
4. Add property accessors (fillStyle, strokeStyle, etc.)
5. Integration test with JS scripts

### Phase 4: Audio Visualization Bridge
1. Implement `AudioDataBridge` class
2. Expose SharedArrayBuffer to JS
3. Create example visualization (spectrum + waveform)
4. Test with real audio plugin scenario

---

## Files to Create/Modify

**New files (mgfx):**
- `include/mgfx/mgfx_canvas.h` - C++ canvas API
- `src/canvas/mgfx_canvas.cpp` - C++ implementation
- `src/mgfx_canvas_js.h` - JS binding layer
- `src/mgfx_canvas_js.cpp` - JS binding implementation
- `src/mgfx_audio_bridge.h` - Audio data sharing
- `src/mgfx_audio_bridge.cpp` - Implementation
- `examples/audio_viz/` - Audio visualization example

**CHOC extension (fork or PR to Tracktion):**
- `choc/javascript/choc_javascript.h` - Add to public API:
  - `registerClass()` - Class with finalizer
  - `createSharedArrayBuffer()` - External memory
- `choc/javascript/choc_javascript_QuickJS.h` - QuickJS implementation
- Optionally: `choc/javascript/choc_javascript_V8.h` - V8 implementation

---

## Reference Files

**WindowJS (design reference):**
- `/Users/oli/Dev/windowjs/src/js_api_canvas.h` - Canvas 2D implementation
- `/Users/oli/Dev/windowjs/src/js_api.h` - JsApiWrapper pattern

**CHOC (modification target):**
- `modules/choc/choc/javascript/choc_javascript.h` - Public API
- `modules/choc/choc/javascript/choc_javascript_QuickJS.h` - QuickJS wrapper

**QuickJS class system (lines in choc_javascript_QuickJS.h):**
- Line 8827-8840: `JSClassDef` struct with finalizer
- Line 8842-8843: `JS_NewClassID`, `JS_NewClass`
- Line 12125: `JS_SetClassProto`
- Line 15328-15356: Finalizer invocation during GC

---

## Part 4: Shared Memory for Audio Visualization

Enable real-time audio data sharing between C++ DSP thread and JavaScript visualization.

### Architecture

```
┌─────────────────────────────────────────────────────────┐
│  C++ Audio Thread (real-time)                           │
│  - Writes FFT/waveform data to shared buffer            │
│  - Lock-free ring buffer or double-buffering            │
└─────────────────────────────────────────────────────────┘
                          ↓ (shared memory)
┌─────────────────────────────────────────────────────────┐
│  SharedArrayBuffer                                       │
│  - Allocated once, no copies                            │
│  - Accessible from both C++ and JS                      │
└─────────────────────────────────────────────────────────┘
                          ↓
┌─────────────────────────────────────────────────────────┐
│  JavaScript Visualization                                │
│  - Reads shared buffer via Float32Array view            │
│  - Renders using Canvas API                             │
└─────────────────────────────────────────────────────────┘
```

### QuickJS SharedArrayBuffer API

```cpp
// Create SharedArrayBuffer wrapping external memory
JSValue JS_NewArrayBuffer(JSContext *ctx,
                          uint8_t *buf,           // Your buffer pointer
                          size_t len,             // Size in bytes
                          JSFreeArrayBufferDataFunc *free_func,  // nullptr if C++ owns it
                          void *opaque,           // User data for free_func
                          JS_BOOL is_shared);     // TRUE for SharedArrayBuffer
```

### Implementation

**C++ Audio Data Manager:**

```cpp
namespace mgfx {

class AudioDataBridge {
public:
    AudioDataBridge (choc::javascript::Context& js, size_t fftSize = 2048)
        : fftSize_ (fftSize)
    {
        // Allocate aligned buffer for audio data
        // Layout: [fftMagnitudes (fftSize floats)] [waveform (fftSize floats)]
        bufferSize_ = fftSize * 2 * sizeof(float);
        buffer_ = static_cast<float*>(aligned_alloc (64, bufferSize_));

        // Zero initialize
        std::memset (buffer_, 0, bufferSize_);

        // Expose to JavaScript as SharedArrayBuffer
        exposeToJS (js);
    }

    ~AudioDataBridge()
    {
        free (buffer_);
    }

    // Called from audio thread - lock-free write
    void updateFFT (const float* magnitudes, size_t count)
    {
        count = std::min (count, fftSize_);
        std::memcpy (buffer_, magnitudes, count * sizeof(float));
        std::atomic_thread_fence (std::memory_order_release);
    }

    void updateWaveform (const float* samples, size_t count)
    {
        count = std::min (count, fftSize_);
        std::memcpy (buffer_ + fftSize_, samples, count * sizeof(float));
        std::atomic_thread_fence (std::memory_order_release);
    }

private:
    void exposeToJS (choc::javascript::Context& js);  // Requires CHOC extension

    float* buffer_ = nullptr;
    size_t bufferSize_ = 0;
    size_t fftSize_ = 0;
};

} // namespace mgfx
```

**CHOC Extension for SharedArrayBuffer:**

Add to `choc_javascript_QuickJS.h`:

```cpp
struct QuickJSContext : public Context::Pimpl
{
    // ... existing code ...

    // Create a SharedArrayBuffer from external memory
    // The buffer must remain valid for the lifetime of the JS object
    choc::value::Value createSharedArrayBuffer (void* data, size_t sizeBytes)
    {
        JSValue sab = JS_NewArrayBuffer (context,
                                         static_cast<uint8_t*>(data),
                                         sizeBytes,
                                         nullptr,  // No free func - C++ owns memory
                                         nullptr,
                                         JS_TRUE); // is_shared = true

        // Convert to choc::value and return
        return takeValue (sab).toChocValue();
    }
};
```

**JavaScript Visualization:**

```javascript
// audioData is the SharedArrayBuffer exposed from C++
const fftSize = 2048;
const fftData = new Float32Array(audioData, 0, fftSize);           // First half
const waveformData = new Float32Array(audioData, fftSize * 4, fftSize); // Second half

function drawSpectrum(ctx, width, height) {
    ctx.fillStyle = '#000000';
    ctx.fillRect(0, 0, width, height);

    const barWidth = width / fftSize;
    ctx.fillStyle = '#00ff00';

    for (let i = 0; i < fftSize; i++) {
        // Read directly from shared memory - no copy!
        const magnitude = fftData[i];
        const barHeight = magnitude * height;
        ctx.fillRect(i * barWidth, height - barHeight, barWidth - 1, barHeight);
    }
}

function drawWaveform(ctx, width, height) {
    ctx.strokeStyle = '#00ffff';
    ctx.lineWidth = 2;
    ctx.beginPath();

    const sliceWidth = width / fftSize;
    let x = 0;

    for (let i = 0; i < fftSize; i++) {
        const sample = waveformData[i];  // -1.0 to 1.0
        const y = (sample + 1) * height / 2;

        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);

        x += sliceWidth;
    }

    ctx.stroke();
}

// Animation loop
function render() {
    drawSpectrum(ctx, canvas.width, canvas.height / 2);
    drawWaveform(ctx, canvas.width, canvas.height / 2);
    requestAnimationFrame(render);
}
render();
```

### Synchronization Strategies

**Option A: Memory Fence (Simple)**
```cpp
// Writer (audio thread)
writeData();
std::atomic_thread_fence(std::memory_order_release);

// Reader (JS via visualization loop)
// Reads may see partial updates - acceptable for visualization
```

**Option B: Double Buffering (No Tearing)**
```cpp
class DoubleBuffer {
    float* buffers[2];
    std::atomic<int> readIndex{0};

    void swap() { readIndex.store(1 - readIndex.load()); }
    float* writeBuffer() { return buffers[1 - readIndex.load()]; }
    float* readBuffer() { return buffers[readIndex.load()]; }
};
```

**Option C: Atomics (Full Sync)**
```javascript
// Use Atomics.load for guaranteed visibility
const value = Atomics.load(int32View, index);
```

### Files to Add

- `src/mgfx_audio_bridge.h` - AudioDataBridge class
- `src/mgfx_audio_bridge.cpp` - Implementation

### CHOC Extension Required

Add to `choc::javascript::Context`:
```cpp
/// Create a SharedArrayBuffer from external memory
/// The memory must remain valid while JS can access the buffer
choc::value::Value createSharedArrayBuffer (void* data, size_t sizeBytes);

/// Create a typed array view on a SharedArrayBuffer
choc::value::Value createFloat32Array (const choc::value::Value& sab,
                                        size_t byteOffset = 0,
                                        size_t length = 0);
```

---

## Open Questions Resolved

| Question | Decision |
|----------|----------|
| Memory management | GC-based via CHOC finalizer extension |
| API scope | Core drawing (paths, fill/stroke, transforms, text) |
| JS API style | Class-based (Path2D, CanvasRenderingContext2D) |
| Engine choice | Start with QuickJS, design allows V8 later |
| Audio shared memory | QuickJS SharedArrayBuffer - no V8 required |
| Sync strategy | Memory fence (simple) or double-buffer (no tearing) |
