#pragma once

namespace mgfx {
namespace waveform_shaders {

// LOD waveform shader - renders min/max bars for zoomed-out view
// Uses instanced rendering: one instance per mip
constexpr const char* LOD_SHADER = R"(
struct Uniforms {
    viewStartSample: f32,
    viewEndSample: f32,
    viewWidth: f32,
    viewHeight: f32,
    waveformTop: f32,
    waveformHeight: f32,
    mipOffset: u32,
    mipCount: u32,
    colorMix: f32,
    waveformColor: vec4f,
    rmsColor: vec4f,
}

struct MipData {
    min: f32,
    max: f32,
    rms: f32,
    colorPacked: u32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var<storage, read> mips: array<MipData>;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) localY: f32,
    @location(1) rmsLevel: f32,
    @location(2) color: vec4f,
}

@vertex
fn vs_main(
    @builtin(vertex_index) vertexIndex: u32,
    @builtin(instance_index) instanceIndex: u32
) -> VertexOutput {
    let mipIndex = u.mipOffset + instanceIndex;
    let mip = mips[mipIndex];

    // X coordinates for this mip bar
    let barWidth = u.viewWidth / f32(u.mipCount);
    let x0 = f32(instanceIndex) * barWidth;
    let x1 = x0 + barWidth;

    // Y coordinates based on min/max (samples are -1 to 1)
    let yCenter = u.waveformTop + u.waveformHeight * 0.5;
    let yScale = u.waveformHeight * 0.5 * 0.95; // 95% to leave margin

    let yMin = yCenter - mip.min * yScale; // min is negative, goes down
    let yMax = yCenter - mip.max * yScale; // max is positive, goes up

    // Quad vertices (2 triangles = 6 vertices)
    // 0=BL, 1=BR, 2=TL, 3=TL, 4=BR, 5=TR
    var pos: vec2f;
    var localY: f32;
    switch (vertexIndex % 6u) {
        case 0u: { pos = vec2f(x0, yMin); localY = -1.0; }
        case 1u: { pos = vec2f(x1, yMin); localY = -1.0; }
        case 2u: { pos = vec2f(x0, yMax); localY = 1.0; }
        case 3u: { pos = vec2f(x0, yMax); localY = 1.0; }
        case 4u: { pos = vec2f(x1, yMin); localY = -1.0; }
        case 5u, default: { pos = vec2f(x1, yMax); localY = 1.0; }
    }

    // Convert to NDC (-1 to 1)
    let ndcX = (pos.x / u.viewWidth) * 2.0 - 1.0;
    let ndcY = 1.0 - (pos.y / u.viewHeight) * 2.0;

    // Unpack per-mip color (RGB565)
    let r = f32((mip.colorPacked >> 11u) & 0x1Fu) / 31.0;
    let g = f32((mip.colorPacked >> 5u) & 0x3Fu) / 63.0;
    let b = f32(mip.colorPacked & 0x1Fu) / 31.0;
    let sampleColor = vec4f(r, g, b, 1.0);

    // Mix with default color
    let finalColor = mix(u.waveformColor, sampleColor, u.colorMix);

    // RMS level as fraction of bar height
    let barHeight = abs(mip.max - mip.min);
    let rmsLevel = select(0.0, mip.rms / (barHeight * 0.5), barHeight > 0.0001);

    var out: VertexOutput;
    out.position = vec4f(ndcX, ndcY, 0.0, 1.0);
    out.localY = localY;
    out.rmsLevel = clamp(rmsLevel, 0.0, 1.0);
    out.color = finalColor;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // RMS shading: brighter inside RMS range, darker outside
    let absY = abs(in.localY);
    let inRMS = absY <= in.rmsLevel;

    // Gradient from edge to center
    let edgeFade = 1.0 - absY * 0.3;
    let rmsBrightness = select(0.5, 0.9, inRMS);

    return vec4f(in.color.rgb * rmsBrightness * edgeFade, in.color.a);
}
)";

// Sample-level shader - renders individual samples with curve
// Uses line strip for curve and point sprites for dots
constexpr const char* SAMPLE_CURVE_SHADER = R"(
struct Uniforms {
    viewStartSample: f32,
    viewEndSample: f32,
    viewWidth: f32,
    viewHeight: f32,
    waveformTop: f32,
    waveformHeight: f32,
    sampleOffset: u32,
    sampleCount: u32,
    pixelsPerSample: f32,
    curveColor: vec4f,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var<storage, read> samples: array<f32>;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec4f,
}

// Sinc function for ideal reconstruction
fn sinc(x: f32) -> f32 {
    if (abs(x) < 0.0001) {
        return 1.0;
    }
    let px = 3.14159265 * x;
    return sin(px) / px;
}

// Lanczos-3 kernel for high-quality interpolation
fn lanczos3(x: f32) -> f32 {
    if (abs(x) < 0.0001) {
        return 1.0;
    }
    if (abs(x) >= 3.0) {
        return 0.0;
    }
    return sinc(x) * sinc(x / 3.0);
}

// Interpolate sample value at fractional position
fn interpolateSample(pos: f32) -> f32 {
    var sum = 0.0;
    var weightSum = 0.0;

    let iPos = i32(floor(pos));
    let frac = pos - floor(pos);

    // Sum contributions from nearby samples (Lanczos-3 uses 6 samples)
    for (var i = -2; i <= 3; i++) {
        let sampleIdx = iPos + i;
        if (sampleIdx >= 0 && u32(sampleIdx) < u.sampleCount) {
            let x = frac - f32(i);
            let w = lanczos3(x);
            sum += samples[u.sampleOffset + u32(sampleIdx)] * w;
            weightSum += w;
        }
    }

    return select(0.0, sum / weightSum, weightSum > 0.0001);
}

@vertex
fn vs_main(
    @builtin(vertex_index) vertexIndex: u32
) -> VertexOutput {
    // Multiple vertices per pixel for smooth curve
    let subPixelCount = 4u;
    let pixelX = f32(vertexIndex) / f32(subPixelCount);

    // Sample position for this vertex
    let samplePos = u.viewStartSample + pixelX / u.pixelsPerSample - f32(u.sampleOffset);

    // Interpolate sample value
    let y = interpolateSample(samplePos);

    // Convert to screen coords
    let screenX = pixelX;
    let yCenter = u.waveformTop + u.waveformHeight * 0.5;
    let screenY = yCenter - y * (u.waveformHeight * 0.5 * 0.95);

    // Convert to NDC
    let ndcX = (screenX / u.viewWidth) * 2.0 - 1.0;
    let ndcY = 1.0 - (screenY / u.viewHeight) * 2.0;

    var out: VertexOutput;
    out.position = vec4f(ndcX, ndcY, 0.0, 1.0);
    out.color = u.curveColor;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return in.color;
}
)";

// Sample points shader - renders dots at each sample
constexpr const char* SAMPLE_POINTS_SHADER = R"(
struct Uniforms {
    viewStartSample: f32,
    viewEndSample: f32,
    viewWidth: f32,
    viewHeight: f32,
    waveformTop: f32,
    waveformHeight: f32,
    sampleOffset: u32,
    sampleCount: u32,
    pixelsPerSample: f32,
    pointSize: f32,
    pointColor: vec4f,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var<storage, read> samples: array<f32>;
@group(0) @binding(2) var<storage, read> colors: array<u32>;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) color: vec4f,
}

@vertex
fn vs_main(
    @builtin(vertex_index) vertexIndex: u32,
    @builtin(instance_index) instanceIndex: u32
) -> VertexOutput {
    let sampleIdx = u.sampleOffset + instanceIndex;
    let sampleValue = samples[sampleIdx];

    // Sample X position on screen
    let sampleX = (f32(instanceIndex) + f32(u.sampleOffset) - u.viewStartSample) * u.pixelsPerSample;

    // Y position
    let yCenter = u.waveformTop + u.waveformHeight * 0.5;
    let screenY = yCenter - sampleValue * (u.waveformHeight * 0.5 * 0.95);

    // Point sprite vertices (quad)
    let halfSize = u.pointSize * 0.5;
    let offsets = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(-1.0, 1.0),
        vec2f(-1.0, 1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0)
    );
    let offset = offsets[vertexIndex % 6u] * halfSize;

    let screenX = sampleX + offset.x;
    let screenYFinal = screenY + offset.y;

    // Convert to NDC
    let ndcX = (screenX / u.viewWidth) * 2.0 - 1.0;
    let ndcY = 1.0 - (screenYFinal / u.viewHeight) * 2.0;

    // Get color (use per-sample if available, otherwise default)
    var color = u.pointColor;
    if (instanceIndex < arrayLength(&colors)) {
        let packed = colors[instanceIndex];
        if (packed != 0u) {
            let r = f32((packed >> 11u) & 0x1Fu) / 31.0;
            let g = f32((packed >> 5u) & 0x3Fu) / 63.0;
            let b = f32(packed & 0x1Fu) / 31.0;
            color = vec4f(r, g, b, 1.0);
        }
    }

    var out: VertexOutput;
    out.position = vec4f(ndcX, ndcY, 0.0, 1.0);
    out.uv = offsets[vertexIndex % 6u]; // -1 to 1
    out.color = color;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Circular point with soft edge
    let dist = length(in.uv);
    let alpha = 1.0 - smoothstep(0.6, 1.0, dist);

    if (alpha < 0.01) {
        discard;
    }

    return vec4f(in.color.rgb, in.color.a * alpha);
}
)";

// Zero line shader - draws horizontal line at y=0
constexpr const char* ZERO_LINE_SHADER = R"(
struct Uniforms {
    viewWidth: f32,
    viewHeight: f32,
    waveformTop: f32,
    waveformHeight: f32,
    lineColor: vec4f,
}

@group(0) @binding(0) var<uniform> u: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec4f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    // Two vertices for a line across the waveform
    let yCenter = u.waveformTop + u.waveformHeight * 0.5;

    var x: f32;
    switch (vertexIndex) {
        case 0u: { x = 0.0; }
        case 1u, default: { x = u.viewWidth; }
    }

    let ndcX = (x / u.viewWidth) * 2.0 - 1.0;
    let ndcY = 1.0 - (yCenter / u.viewHeight) * 2.0;

    var out: VertexOutput;
    out.position = vec4f(ndcX, ndcY, 0.0, 1.0);
    out.color = u.lineColor;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return in.color;
}
)";

} // namespace waveform_shaders
} // namespace mgfx
