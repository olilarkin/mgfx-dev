# Post-Processing System

MGFX includes a WebGPU-based post-processing pipeline that applies full-screen effects on top of Skia canvas output. Effects are chainable and can be controlled via C++ or JavaScript APIs.

## Architecture

```
Skia Canvas → Scene Texture → Effect Chain → Swapchain → Overlay Canvas → ImGui → Screen
                                   │
                        ┌──────────┴──────────┐
                        │  Ping-Pong Buffers  │
                        │  Effect1 → Effect2  │
                        └─────────────────────┘
```

The pipeline renders Skia content to an intermediate texture, processes it through a chain of effects using ping-pong buffers, then outputs to the swapchain. The **overlay canvas** renders after post-processing for crisp HUD elements, followed by ImGui.

### HUD Rendering (Overlay Canvas)

When using post-processing effects like CRT or bloom, HUD elements (score, lives, text) can become distorted. The overlay canvas solves this by rendering *after* effects are applied:

**JavaScript:**
```javascript
// Game scene - affected by CRT shader
postprocess.addEffect('crt');
postprocess.setEffectParam('crt', 'scanlineIntensity', 0.4);
postprocess.setEffectParam('crt', 'curvature', 0.06);

function draw(t) {
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    drawGameScene();  // Goes through post-processing
    requestAnimationFrame(draw);
}

// HUD - NOT affected by post-processing (crisp text)
setOverlayRender(function() {
    overlayCtx.font = '24px monospace';
    overlayCtx.fillStyle = '#fff';
    overlayCtx.fillText('SCORE: ' + score, 20, 40);
});

requestAnimationFrame(draw);
```

**C++:**
```cpp
// Capture an initialized SkFont by value for the callback.
window->setOverlayRenderCallback([font](SkCanvas* canvas) {
    // Render crisp HUD elements here
    SkPaint paint;
    paint.setColor(SK_ColorWHITE);
    canvas->drawString("SCORE: 1000", 20, 40, font, paint);
});
```

See the JavaScript scripting documentation for full overlay canvas and ImGui API reference.

## Built-in Effects

| Effect | Parameters | Description |
|--------|------------|-------------|
| `vignette` | intensity, radius, softness | Edge darkening |
| `pixelate` | pixelSize | Retro pixelation |
| `chromatic` | amount, angle | RGB channel separation |
| `colorgrade` | saturation, contrast, brightness, gamma, temperature | Color adjustment |
| `crt` | scanlineIntensity, curvature, chromaticAberration, vignetteIntensity, flickerIntensity, noiseIntensity | CRT monitor simulation |
| `filmgrain` | intensity, speed, colored | Film grain overlay |
| `bloom` | threshold, intensity, blurPasses (C++ only) | Glow on bright areas |

## C++ API

### Basic Usage

```cpp
#include <mgfx/mgfx_postprocess.h>
#include <mgfx/mgfx_postprocess_effects.h>

// Keep the pipeline alive while attached to the window.
auto pipeline = mgfx::PostProcessPipeline::Create(
    window->device(),
    window->queue(),
    window->pixelWidth(),
    window->pixelHeight(),
    window->surfaceFormat()
);

// Attach to window
window->setPostProcessPipeline(pipeline.get());

// Add effects
auto vignette = mgfx::createEffect("vignette");
vignette->setFloat("intensity", 0.5f);
pipeline->addEffect(std::move(vignette));

auto bloom = mgfx::createEffect("bloom");
bloom->setFloat("threshold", 0.7f);
bloom->setFloat("intensity", 1.5f);
bloom->setInt("blurPasses", 4);
pipeline->addEffect(std::move(bloom));
```

### Managing Effects

```cpp
// Get effect by name
if (auto* effect = pipeline->getEffect("bloom")) {
    effect->setEnabled(false);
    effect->setFloat("intensity", 2.0f);
}

// Remove effect
pipeline->removeEffect("vignette");

// Toggle entire pipeline
pipeline->setEnabled(false);

// Handle window resize
pipeline->resize(newWidth, newHeight);

// Update time for animated effects (CRT flicker, film grain)
window->setPostProcessTime(animationTime);
```

### Window Integration

When a post-process pipeline is attached to a window, Skia rendering automatically targets an intermediate texture. The pipeline processes and outputs to the swapchain before ImGui overlay.

```cpp
window->setSkiaRenderCallback([](SkCanvas* canvas) {
    // Your Skia drawing code
    // Output goes through post-processing automatically
});
```

## JavaScript API

Add each effect by name and set its parameters individually. The native
binding ignores a second options argument to `addEffect`. JavaScript
`setEffectParam` calls the float setter, so integer-only settings such
as bloom's `blurPasses` keep their defaults.

```javascript
postprocess.addEffect('crt');
postprocess.setEffectParam('crt', 'scanlineIntensity', 0.3);
postprocess.setEffectParam('crt', 'curvature', 0.02);
postprocess.setEffectParam('crt', 'noiseIntensity', 0.05);

postprocess.addEffect('bloom');
postprocess.setEffectParam('bloom', 'threshold', 0.6);
postprocess.setEffectParam('bloom', 'intensity', 1.5);

// Modify effect parameters
postprocess.setEffectParam('bloom', 'intensity', 2.0);

// Enable/disable individual effects
postprocess.setEffectEnabled('bloom', false);

// Remove effect
postprocess.removeEffect('crt');

// Toggle entire pipeline
postprocess.enabled = false;
```

### Complete JavaScript Example

```javascript
// Neon glow effect
postprocess.addEffect('bloom');
postprocess.setEffectParam('bloom', 'threshold', 0.5);
postprocess.setEffectParam('bloom', 'intensity', 2.0);

function draw(t) {
    ctx.fillStyle = '#000011';
    ctx.fillRect(0, 0, canvas.width, canvas.height);

    // Bright elements will glow
    ctx.fillStyle = '#ff00ff';
    ctx.beginPath();
    ctx.arc(400, 300, 50, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#00ffff';
    ctx.font = '48px sans-serif';
    ctx.fillText('NEON', 350, 400);

    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

## Effect Details

### Vignette
Darkens the edges of the screen for a cinematic look.
- `intensity` (0-1): Strength of the darkening effect
- `radius` (0-1): How far from center the effect starts
- `softness` (0-1): Gradient smoothness

### Pixelate
Creates a retro pixel art appearance.
- `pixelSize` (1-32): Size of each "pixel" block

### Chromatic Aberration
Separates RGB channels for a lens distortion effect.
- `amount` (0-0.05): Separation distance
- `angle` (radians): Direction of separation

### Color Grade
Comprehensive color adjustment.
- `saturation` (0-2): Color intensity (1 = normal)
- `contrast` (0.5-2): Tonal range (1 = normal)
- `brightness` (-1 to 1): Overall lightness (0 = normal)
- `gamma` (0.5-2): Mid-tone adjustment (1 = normal)
- `temperature` (-1 to 1): Warm/cool shift (0 = normal)

### CRT
Simulates a CRT monitor display.
- `scanlineIntensity` (0-1): Visibility of scan lines
- `curvature` (0-0.1): Screen barrel distortion
- `chromaticAberration` (0-0.02): RGB fringing
- `vignetteIntensity` (0-1): Edge darkening
- `flickerIntensity` (0-0.1): Brightness variation
- `noiseIntensity` (0-0.2): Static noise

### Film Grain
Adds animated film grain texture.
- `intensity` (0-0.5): Grain visibility
- `speed` (1-30): Animation speed
- `colored` selects colored (1) or monochrome (0) grain. Use numeric values in JavaScript.

### Bloom
Creates a glow around bright areas.
- `threshold` (0-1): Brightness cutoff for glow
- `intensity` (0-3): Glow strength
- `blurPasses` controls blur iterations (1–10, default 3). Set it with `setInt` in C++.

## Performance Considerations

1. **Effect Order**: Effects are processed in the order added. Place expensive effects (bloom) after cheaper ones.

2. **Bloom performance** depends on the number of blur passes. C++ callers can lower `blurPasses`.

3. **Resolution** affects the cost of the full-size output and intermediate passes. Bloom uses half-resolution textures for its blur.

4. **Disable When Not Needed**: Use `pipeline->setEnabled(false)` to bypass all processing when effects aren't needed.

## Creating Custom Effects

Inherit from `PostProcessEffect` to create custom shaders:

```cpp
class MyEffect : public mgfx::PostProcessEffect {
public:
    const char* name() const override { return "myeffect"; }

    bool initialize(const mgfx::PostProcessContext& ctx) override {
        // Keep the pipeline alive while attached to the window., uniform buffer, sampler
        return true;
    }

    void process(WGPUTextureView input, WGPUTextureView output,
                 WGPUCommandEncoder encoder,
                 const mgfx::PostProcessContext& ctx) override {
        // Render fullscreen quad with your shader
    }

    void setFloat(const std::string& name, float value) override {
        // Handle parameter updates
    }
};
```

Use the helper methods from `PostProcessEffect`:
- `createFullscreenPipeline()` - Creates a render pipeline for fullscreen effects
- `createLinearSampler()` - Creates a linear filtering sampler

## Files

| File | Purpose |
|------|---------|
| `include/mgfx/mgfx_postprocess.h` | Pipeline and effect base class |
| `src/graphics/mgfx_postprocess.cpp` | Pipeline implementation |
| `include/mgfx/mgfx_postprocess_effects.h` | Built-in effect declarations |
| `src/graphics/mgfx_postprocess_effects.cpp` | Effect implementations with WGSL shaders |
| `examples/postprocess/` | Demo application with ImGui controls |
