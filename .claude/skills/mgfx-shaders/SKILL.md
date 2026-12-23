---
name: mgfx-shaders
description: Write SkSL runtime shaders for MGFX with RuntimeShader. Use for custom shaders, GPU effects, shader uniforms, color filters, or shader compile errors in MGFX C++ apps.
---

# mgfx-shaders Skill

Use this skill when the user asks about custom shaders, SkSL, GPU effects, runtime shaders, or shader uniforms.

## Runtime Shaders (SkSL)

MGFX supports custom GPU shaders via SkSL (Skia Shading Language). SkSL has GLSL-like syntax and compiles to native GPU code (WGSL/Metal/SPIR-V).

## Shader Types

| Type | Entry Point | Use Case |
|------|-------------|----------|
| Shader | `vec4 main(vec2 fragCoord)` | Full-screen effects, procedural graphics |
| ColorFilter | `vec4 main(vec4 inColor)` | Post-processing, color adjustments |
| Blender | `vec4 main(vec4 src, vec4 dst)` | Custom blend modes |

## Basic Usage

```cpp
// Compile shader from string
const char* sksl = R"(
    uniform float2 iResolution;
    uniform float iTime;

    vec4 main(vec2 fragCoord) {
        vec2 uv = fragCoord / iResolution;
        vec3 col = 0.5 + 0.5 * cos(iTime + uv.xyx + vec3(0, 2, 4));
        return vec4(col, 1.0);
    }
)";

auto result = mgfx::RuntimeShader::MakeShader(sksl);
if (!result.ok()) {
    printf("Error: %s\n", result.error.c_str());
    return;
}

// Set uniforms and render
mgfx::UniformData uniforms;
uniforms.set("iResolution", width, height);
uniforms.set("iTime", time);

SkPaint paint;
paint.setShader(result->makeShader(uniforms));
canvas->drawRect(SkRect::MakeWH(width, height), paint);
```

## Load from File

```cpp
auto result = mgfx::RuntimeShader::MakeShaderFromFile("shaders/plasma.sksl");
```

## Load via ResourceManager

```cpp
// With automatic caching
auto result = resources.loadShader("res://shaders/plasma.sksl");

// Specify shader type
auto colorFilter = resources.loadShader("res://shaders/grayscale.sksl",
                                         mgfx::ShaderType::ColorFilter);

// Hot-reload support
resources.evictShader("res://shaders/plasma.sksl");
auto reloaded = resources.loadShader("res://shaders/plasma.sksl");
```

## Supported Uniform Types

| Type | SkSL Declaration | C++ call on `uniforms` |
|------|------------------|------------------------|
| float | `uniform float x;` | `set("x", 1.0f)` |
| vec2 | `uniform float2 pos;` | `set("pos", x, y)` |
| vec3 | `uniform float3 color;` | `set("color", r, g, b)` |
| vec4 | `uniform float4 rect;` | `set("rect", x, y, w, h)` |
| mat2 | `uniform float2x2 m;` | `setMatrix("m", floats, 2, 2)` |
| mat3 | `uniform float3x3 m;` | `setMatrix3x3("m", skMatrix)` |
| mat4 | `uniform float4x4 m;` | `setMatrix("m", floats, 4, 4)` |
| int | `uniform int count;` | `set("count", 5)` |
| ivec2-4 | `uniform int2 size;` | `setInt("size", w, h)` |
| arrays | `uniform float values[10];` | `setFloatArray("values", floats)`, `setIntArray()` |
| color | `layout(color) uniform float4 c;` | `setColor("c", r, g, b, a)` (sRGB, 0-1) |

`floats` is a `std::span<const float>`, such as a `std::array` or `std::vector`. Matrix values are in column-major order;
`setMatrix3x3()` converts an `SkMatrix` for you.

## JavaScript API

```javascript
// Create shader from string
const shader = new RuntimeShader(`
    uniform float2 iResolution;
    uniform float iTime;

    vec4 main(vec2 fragCoord) {
        vec2 uv = fragCoord / iResolution;
        return vec4(uv, 0.5 + 0.5 * sin(iTime), 1.0);
    }
`);

// In a requestAnimationFrame callback: set uniforms
shader.setUniform('iResolution', canvas.width, canvas.height);
shader.setUniform('iTime', performance.now() / 1000);

// Draw with shader
ctx.fillRectWithShader(shader, 0, 0, canvas.width, canvas.height);
// Or fill a shape: ctx.fillWithShader(shader, path2d)

// Load from resource
const effect = RuntimeShader.fromResource('res://shaders/effect.sksl');
```

## Example Shaders

**Gradient:**
```glsl
uniform float2 iResolution;

vec4 main(vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution;
    return vec4(uv.x, uv.y, 1.0 - uv.x, 1.0);
}
```

**Animated circles:**
```glsl
uniform float2 iResolution;
uniform float iTime;

vec4 main(vec2 fragCoord) {
    vec2 uv = (fragCoord * 2.0 - iResolution) / min(iResolution.x, iResolution.y);
    float d = length(uv) - 0.5;
    float pulse = sin(iTime * 3.0) * 0.1;
    vec3 col = d < pulse ? vec3(1.0, 0.5, 0.2) : vec3(0.1);
    return vec4(col, 1.0);
}
```

**Color filter (grayscale):**
```glsl
vec4 main(vec4 inColor) {
    float gray = dot(inColor.rgb, vec3(0.299, 0.587, 0.114));
    return vec4(vec3(gray), inColor.a);
}
```

## RuntimeShader Class Reference

| Method | Description |
|--------|-------------|
| `MakeShader(sksl)` | Compile shader from string |
| `MakeColorFilter(sksl)` | Compile color filter |
| `MakeBlender(sksl)` | Compile blender |
| `MakeShaderFromFile(path)` | Load and compile from file |
| `makeShader(uniforms)` | Create SkShader with uniforms |
| `makeColorFilter(uniforms)` | Create SkColorFilter |
| `makeBlender(uniforms)` | Create SkBlender |
| `ok()` | Check if compilation succeeded |
| `error` | Error message if compilation failed |
