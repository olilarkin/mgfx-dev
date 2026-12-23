---
name: mgfx-postprocess
description: Add full-screen post-processing effects to MGFX apps with PostProcessPipeline. Use for bloom, vignette, CRT, film grain, chromatic aberration, pixelation, color grading, or chaining effects.
---

# mgfx-postprocess Skill

Use this skill when the user asks about post-processing effects, bloom, vignette, CRT effects, film grain, or visual effects pipeline.

## Post-Processing

MGFX includes a WebGPU-based post-processing pipeline that applies full-screen effects on top of Skia canvas output.

**Built-in effects:** vignette, pixelate, chromatic aberration, color grade, CRT simulation, film grain, bloom

## C++ API

```cpp
#include "mgfx_postprocess.h"
#include "mgfx_postprocess_effects.h"

// Create and attach pipeline
auto pipeline = mgfx::PostProcessPipeline::Create(
    window->device(), window->queue(),
    window->pixelWidth(), window->pixelHeight(),
    window->surfaceFormat()
);
window->setPostProcessPipeline(pipeline.get());

// Add effects
auto bloom = mgfx::createEffect("bloom");
bloom->setFloat("threshold", 0.7f);
bloom->setFloat("intensity", 1.5f);
pipeline->addEffect(std::move(bloom));
```

## JavaScript API

```javascript
// Add effects with parameters
postprocess.addEffect('bloom', { threshold: 0.6, intensity: 2.0 });
postprocess.addEffect('crt', { scanlineIntensity: 0.3, curvature: 0.02 });
postprocess.addEffect('vignette', { intensity: 0.5, softness: 0.4 });

// Modify effect parameters
postprocess.setEffectParam('bloom', 'intensity', 1.5);
postprocess.setEffectParam('bloom', 'threshold', 0.8);

// Enable/disable individual effects
postprocess.setEffectEnabled('crt', false);
postprocess.setEffectEnabled('bloom', true);

// Remove effects
postprocess.removeEffect('bloom');

// Bypass all effects
postprocess.enabled = false;
```

## Available Effects

`addEffect()` returns `false` for a name that isn't listed here, and an unknown parameter is ignored.

### bloom
Adds glow to bright areas of the image.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| threshold | float | 0.8 | Brightness threshold for bloom |
| intensity | float | 1.0 | Bloom intensity multiplier |
| blurPasses | int | 3 | Number of blur passes, 1-10 (more = smoother). C++ only, with `setInt()`: setting it from JavaScript has no effect |

### vignette
Darkens the edges of the screen.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| intensity | float | 0.5 | How dark the vignette gets |
| radius | float | 0.75 | Inner radius where the darkening starts (0-1) |
| softness | float | 0.45 | Edge softness (0 = hard, 1 = soft) |

### pixelate
Reduces resolution for a retro pixel art look.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| pixelSize | float | 8.0 | Size of each "pixel" |

### chromatic
Separates RGB channels for a lens distortion effect.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| amount | float | 0.005 | Channel separation (0-0.1) |
| angle | float | 0.0 | Direction in radians |

### crt
Simulates a CRT monitor with scanlines and curvature.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| scanlineIntensity | float | 0.3 | Darkness of scanlines |
| curvature | float | 0.02 | Screen curvature amount |
| chromaticAberration | float | 0.003 | RGB separation |
| vignetteIntensity | float | 0.3 | Edge darkening |
| flickerIntensity | float | 0.02 | Screen flicker |
| noiseIntensity | float | 0.05 | Static noise |

### filmgrain
Adds film grain noise.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| intensity | float | 0.1 | Grain intensity |
| speed | float | 15.0 | Animation speed |
| colored | float | 0 | Above 0.5, colored grain instead of monochrome |

### colorgrade
Adjusts colors.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| brightness | float | 0.0 | Offset, -1 to 1 (0 = unchanged) |
| contrast | float | 1.0 | Contrast multiplier |
| saturation | float | 1.0 | 0 = grayscale, 1 = unchanged |
| gamma | float | 1.0 | Gamma correction |
| temperature | float | 0.0 | -1 = cool, 1 = warm |

## Effect Chaining

Effects are applied in the order they're added:

```javascript
// This order: bloom -> vignette -> crt
postprocess.addEffect('bloom', { intensity: 1.5 });
postprocess.addEffect('vignette', { intensity: 0.3 });
postprocess.addEffect('crt', { scanlineIntensity: 0.2 });
```

## PostProcessPipeline Class Reference

| Method | Description |
|--------|-------------|
| `Create(device, queue, w, h, format)` | Create pipeline |
| `addEffect(effect)` | Add effect to chain |
| `removeEffect(name)` | Remove effect by name |
| `clearEffects()` | Remove all effects |
| `getEffect(name)` | Get effect by name |
| `setEnabled(bool)` | Enable/disable all effects |
| `resize(w, h)` | Handle window resize |
