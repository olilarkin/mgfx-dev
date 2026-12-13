#include "cymatics_gpu_demo.h"
#include "mgfx_fonts.h"
#include "mgfx_graphite.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/effects/SkGradient.h"

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

namespace {

inline WGPUStringView wgpuStr(const char* s) {
    return {s, s ? std::strlen(s) : 0};
}

SkColor withAlpha(uint32_t argb, uint8_t a) {
    return (argb & 0x00FFFFFFu) | (static_cast<uint32_t>(a) << 24);
}

void* getNativeWin(SDL_Window* sdlWin) {
    if (!sdlWin) return nullptr;
#ifdef __APPLE__
    return SDL_GetPointerProperty(SDL_GetWindowProperties(sdlWin),
                                  SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#elif defined(_WIN32)
    return SDL_GetPointerProperty(SDL_GetWindowProperties(sdlWin),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#else
    return nullptr;
#endif
}

struct ParticleGPU {
    float pos[2];
    float vel[2];
    float energy;
    float seed;
    float band;
    float pad;
};
static_assert(sizeof(ParticleGPU) == 32, "ParticleGPU must be 32 bytes");

struct SimUniformsGPU {
    float dt;
    float time;
    float aspect;
    uint32_t mode;

    float bass;
    float mid;
    float treble;
    float beat;

    float chladniN;
    float chladniM;
    uint32_t palette;
    int32_t mouseMode;

    float mouseX;
    float mouseY;
    float centroid;
    float particleScale;
};
static_assert(sizeof(SimUniformsGPU) == 64, "SimUniformsGPU must be 64 bytes");

const char* kComputeWGSL = R"(
struct Particle {
    pos: vec2f,
    vel: vec2f,
    energy: f32,
    seed: f32,
    band: f32,
    pad: f32,
}

struct SimUniforms {
    dt: f32,
    time: f32,
    aspect: f32,
    mode: u32,
    bass: f32,
    mid: f32,
    treble: f32,
    beat: f32,
    chladniN: f32,
    chladniM: f32,
    palette: u32,
    mouseMode: i32,
    mousePos: vec2f,
    centroid: f32,
    particleScale: f32,
}

@group(0) @binding(0) var<storage, read_write> particles: array<Particle>;
@group(0) @binding(1) var<uniform> u: SimUniforms;
@group(0) @binding(2) var<uniform> spectrum: array<vec4f, 16>;

fn sampleBand(normIdx: f32) -> f32 {
    let idx = clamp(u32(normIdx * 63.0), 0u, 63u);
    let v = spectrum[idx / 4u];
    let c = idx % 4u;
    if (c == 0u) { return v.x; }
    if (c == 1u) { return v.y; }
    if (c == 2u) { return v.z; }
    return v.w;
}

fn hash21(p: vec2f) -> f32 {
    var q = fract(p * vec2f(123.34, 456.21));
    q += dot(q, q + 45.32);
    return fract(q.x * q.y);
}

fn valueNoise(p: vec2f) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let s = f * f * (3.0 - 2.0 * f);
    let a = hash21(i);
    let b = hash21(i + vec2f(1.0, 0.0));
    let c = hash21(i + vec2f(0.0, 1.0));
    let d = hash21(i + vec2f(1.0, 1.0));
    return mix(mix(a, b, s.x), mix(c, d, s.x), s.y);
}

fn fbm(p: vec2f) -> f32 {
    var v = 0.0;
    var a = 0.5;
    var q = p;
    for (var i = 0; i < 3; i++) {
        v += a * valueNoise(q);
        q = q * 2.03 + vec2f(17.1, 31.7);
        a *= 0.5;
    }
    return v;
}

// Chladni resonant standing wave plate potential
fn chladniVal(p: vec2f, n: f32, m: f32) -> f32 {
    let pi = 3.14159265;
    let x = p.x * 1.15;
    let y = p.y * 1.15;
    let f1 = cos(n * pi * x) * cos(m * pi * y) - cos(m * pi * x) * cos(n * pi * y);
    // Secondary harmonic ring blend for circular symmetry richness
    let r = length(p);
    let ang = atan2(p.y, p.x);
    let f2 = sin(r * pi * (n + m) * 0.62) * cos(ang * floor(n + m) * 0.5);
    return mix(f1, f2, 0.24 + 0.14 * sin(u.time * 0.25));
}

@compute @workgroup_size(256)
fn cs_main(@builtin(global_invocation_id) gid: vec3u) {
    let idx = gid.x;
    if (idx >= arrayLength(&particles)) { return; }

    var p = particles[idx];
    let dt = clamp(u.dt, 0.001, 0.033);
    let specE = sampleBand(p.band);
    let t = u.time;

    var force = vec2f(0.0, 0.0);
    var damping = 0.90;
    var targetEnergy = 0.2 + specE * 1.2;

    if (u.mode == 0u) {
        // ── Mode 0: Chladni Cymatics Resonance Plate ──────────────────────────
        let eps = 0.008;
        let f0 = chladniVal(p.pos, u.chladniN, u.chladniM);
        let fx = chladniVal(p.pos + vec2f(eps, 0.0), u.chladniN, u.chladniM) - f0;
        let fy = chladniVal(p.pos + vec2f(0.0, eps), u.chladniN, u.chladniM) - f0;
        let grad = vec2f(fx, fy) / eps;

        // Restoring force pushes particles toward nodal lines f(x,y) == 0
        force = -grad * f0 * (1.8 + 1.4 * u.mid);

        // Acoustic standing-wave vibration agitates particles away from antinodes
        let jitterAng = hash21(vec2f(p.seed * 91.7 + t * 1.7, f32(idx) * 0.0013)) * 6.28318;
        let vibAmp = abs(f0) * (0.65 + 2.8 * u.bass + 3.2 * u.beat + 1.5 * specE);
        force += vec2f(cos(jitterAng), sin(jitterAng)) * vibAmp;

        // Gentle circular plate containment
        let r = length(p.pos);
        if (r > 0.86) {
            force -= normalize(p.pos) * (r - 0.86) * 14.0;
        }
        damping = 0.84;
        // Brightest right on the crisp luminous nodal lines + harmonic shimmer
        let nodalGlow = exp(-abs(f0) * 9.0);
        targetEnergy = 0.15 + nodalGlow * (0.95 + 1.2 * u.bass + 0.8 * specE) + u.beat * 0.45;
    } else if (u.mode == 1u) {
        // ── Mode 1: Audio-Reactive Curl-Noise Fluid Nebula ────────────────────
        let scale = 2.4 + 0.8 * u.centroid;
        let q = p.pos * scale + vec2f(t * 0.16, -t * 0.12);
        let eps = 0.02;
        let n1 = fbm(q + vec2f(0.0, eps));
        let n2 = fbm(q - vec2f(0.0, eps));
        let n3 = fbm(q + vec2f(eps, 0.0));
        let n4 = fbm(q - vec2f(eps, 0.0));
        let curl = vec2f((n1 - n2), -(n3 - n4)) / (2.0 * eps);

        let r = length(p.pos) + 0.001;
        let radialDir = p.pos / r;
        let swirl = vec2f(-radialDir.y, radialDir.x);

        // Beat shockwave ring + gentle return pull
        let ringDist = abs(r - (0.28 + 0.48 * fract(t * 0.35 + p.band * 0.3)));
        let shock = exp(-ringDist * ringDist * 45.0) * (1.2 + 3.8 * u.beat);

        force = curl * (1.3 + 2.4 * u.mid + 1.8 * specE)
              + swirl * (0.35 + 1.1 * u.treble)
              + radialDir * shock
              - p.pos * (0.45 + 0.35 * r * r);

        damping = 0.91;
        targetEnergy = 0.18 + length(p.vel) * 0.85 + specE * 1.1 + shock * 0.35;
    } else if (u.mode == 2u) {
        // ── Mode 2: 3D-Projected Harmonic Attractor / Torus Caustic Ribbons ───
        // Each particle orbits a luminous 3D braided harmonic manifold whose
        // frequency ratios and symmetry morph live with bass/mid/treble energy.
        let s = f32(idx) / 131072.0;
        let strand = floor(p.seed * 7.0);
        let strandSpec = sampleBand(strand / 6.0);
        let spread = (fract(p.seed * 37.3) - 0.5) * 0.018;
        let theta = s * 6.2831853 * 3.0 + t * (0.28 + 0.25 * u.mid);
        let phi   = strand * (6.2831853 / 7.0) + theta * 2.0 - t * 0.4;

        let rMajor = 0.52 + 0.11 * sin(3.0 * theta + t * 0.6) + 0.16 * strandSpec;
        let rMinor = 0.22 + 0.08 * cos(5.0 * theta - t * 0.5) + 0.10 * u.bass + spread;

        // 3D braided torus-knot ribbon strands
        let x3 = (rMajor + rMinor * cos(phi)) * cos(theta);
        let y3 = (rMajor + rMinor * cos(phi)) * sin(theta);
        let z3 = rMinor * sin(phi) + 0.20 * sin(2.0 * theta + t * 0.4);

        // Rotate smoothly in 3D space
        let rotA = t * 0.34;
        let rotB = 0.72 + 0.32 * sin(t * 0.23);
        let rx = x3 * cos(rotA) - z3 * sin(rotA);
        let rz = x3 * sin(rotA) + z3 * cos(rotA);
        let ry = y3 * cos(rotB) - rz * sin(rotB);
        let rz2 = y3 * sin(rotB) + rz * cos(rotB);

        // Perspective projection
        let persp = 1.65 / (2.05 - rz2);
        let destPos = vec2f(rx, ry) * persp * (1.0 + 0.12 * u.beat);

        let delta = destPos - p.pos;
        p.vel = mix(p.vel, delta * 3.5, 0.25);
        p.pos = mix(p.pos, destPos, clamp(dt * 8.5, 0.06, 0.28));
        if (u.mouseMode != 0) {
            let mPos = vec2f(u.mousePos.x * u.aspect, u.mousePos.y);
            let mDiff = mPos - p.pos;
            let md2 = dot(mDiff, mDiff) + 0.02;
            let mDir = mDiff * inverseSqrt(md2);
            let mFall = exp(-md2 * 2.5);
            p.pos += select(-mDir, vec2f(-mDir.y, mDir.x) + mDir * 0.4, u.mouseMode > 0) * mFall * dt * 2.2;
        }
        p.energy = mix(p.energy, clamp(0.28 + clamp((rz2 + 0.7) * 0.7, 0.1, 1.3) + strandSpec * 1.1 + u.beat * 0.4, 0.08, 2.2), 0.18);
        particles[idx] = p;
        return;
    } else {
        // ── Mode 3: Multi-Pole Magnetic Ferrofluid Filaments ──────────────────
        var field = vec2f(0.0, 0.0);
        var minPoleD = 10.0;
        let poles = 6;
        for (var i = 0; i < poles; i++) {
            let fi = f32(i);
            let ang = fi * (6.28318 / f32(poles)) + t * 0.22 * select(-1.0, 1.0, (i % 2) == 0);
            let rad = 0.44 + 0.14 * sin(t * 0.8 + fi * 1.5) + 0.12 * u.bass;
            let polePos = vec2f(cos(ang), sin(ang)) * rad;
            let diff = p.pos - polePos;
            let d2 = dot(diff, diff) + 0.012;
            let d = sqrt(d2);
            minPoleD = min(minPoleD, d);
            let polarity = select(-1.0, 1.0, (i % 2) == 0);
            let dir = diff / d;
            // Pure dipole flux vector: radiates out of N poles into S poles
            field += dir * (polarity / (d2 * 1.8 + 0.04));
        }
        // Align particles cleanly along magnetic field stream curves + standing rings
        let fLen = length(field) + 0.001;
        let fDir = field / fLen;
        let fluxRing = sin(minPoleD * 22.0 - t * 2.5 - u.bass * 4.0);
        let perp = vec2f(-fDir.y, fDir.x);
        force = fDir * (1.8 + 1.6 * u.mid) + perp * fluxRing * (1.4 + 2.2 * u.treble)
              - p.pos * (0.95 + 0.7 * dot(p.pos, p.pos));
        damping = 0.86;
        targetEnergy = 0.18 + clamp(fLen * 0.06, 0.0, 1.3) + abs(fluxRing) * 0.45 + specE * 0.7;
    }

    // Interactive cursor magnetic vortex / repulsor
    if (u.mouseMode != 0) {
        let mPos = vec2f(u.mousePos.x * u.aspect, u.mousePos.y);
        let diff = mPos - p.pos;
        let d2 = dot(diff, diff) + 0.015;
        let dist = sqrt(d2);
        let dir = diff / dist;
        let tang = vec2f(-dir.y, dir.x);
        let falloff = exp(-d2 * 2.8);
        if (u.mouseMode > 0) {
            force += (dir * 3.8 + tang * 4.5) * falloff;
        } else {
            force -= dir * 8.5 * falloff;
        }
        targetEnergy += falloff * 1.2;
    }

    p.vel = (p.vel + force * dt) * damping;
    // Clamp velocity
    let spd = length(p.vel);
    if (spd > 2.6) {
        p.vel = p.vel * (2.6 / spd);
    }
    p.pos += p.vel * dt;

    // Respawn stray particles smoothly inside plate
    let maxBound = max(u.aspect, 1.0) * 1.05;
    if (abs(p.pos.x) > maxBound || abs(p.pos.y) > 1.05) {
        let a = hash21(vec2f(p.seed * 19.3 + t, f32(idx))) * 6.28318;
        let rad = sqrt(hash21(vec2f(f32(idx) * 0.17, p.seed + t))) * 0.82;
        p.pos = vec2f(cos(a), sin(a)) * rad;
        p.vel = vec2f(0.0, 0.0);
    }

    p.energy = mix(p.energy, clamp(targetEnergy, 0.05, 2.5), 0.16);
    particles[idx] = p;
}
)";

const char* kRenderWGSL = R"(
struct Particle {
    pos: vec2f,
    vel: vec2f,
    energy: f32,
    seed: f32,
    band: f32,
    pad: f32,
}

struct SimUniforms {
    dt: f32,
    time: f32,
    aspect: f32,
    mode: u32,
    bass: f32,
    mid: f32,
    treble: f32,
    beat: f32,
    chladniN: f32,
    chladniM: f32,
    palette: u32,
    mouseMode: i32,
    mousePos: vec2f,
    centroid: f32,
    particleScale: f32,
}

@group(0) @binding(0) var<storage, read> particles: array<Particle>;
@group(0) @binding(1) var<uniform> u: SimUniforms;

struct VSOut {
    @builtin(position) pos: vec4f,
    @location(0) localUV: vec2f,
    @location(1) color: vec3f,
    @location(2) alpha: f32,
}

fn paletteColor(pal: u32, t: f32, e: f32) -> vec3f {
    let x = clamp(t, 0.0, 1.0);
    if (pal == 0u) {
        // Bioluminescent Deep Indigo -> Electric Cyan -> Hot Magenta
        let c0 = vec3f(0.06, 0.20, 1.00);
        let c1 = vec3f(0.00, 0.88, 1.00);
        let c2 = vec3f(1.00, 0.14, 0.82);
        var col = mix(c0, c1, smoothstep(0.0, 0.50, x));
        col = mix(col, c2, smoothstep(0.45, 1.0, x));
        return col * (0.85 + 0.45 * clamp(e, 0.0, 1.5));
    } else if (pal == 1u) {
        // Solar Plasma: Deep Crimson -> Molten Orange -> Electric Gold
        let c0 = vec3f(0.95, 0.06, 0.20);
        let c1 = vec3f(1.00, 0.42, 0.02);
        let c2 = vec3f(1.00, 0.88, 0.22);
        var col = mix(c0, c1, smoothstep(0.0, 0.5, x));
        col = mix(col, c2, smoothstep(0.5, 1.0, x));
        return col * (0.85 + 0.45 * clamp(e, 0.0, 1.5));
    } else if (pal == 2u) {
        // Northern Aurora: Vivid Emerald -> Electric Teal -> Deep Violet
        let c0 = vec3f(0.02, 1.00, 0.48);
        let c1 = vec3f(0.02, 0.72, 1.00);
        let c2 = vec3f(0.68, 0.14, 1.00);
        var col = mix(c0, c1, smoothstep(0.0, 0.5, x));
        col = mix(col, c2, smoothstep(0.5, 1.0, x));
        return col * (0.85 + 0.45 * clamp(e, 0.0, 1.5));
    } else {
        // Iridescent Spectral Rainbow
        let phase = 6.28318 * (x * 0.85 + u.time * 0.04 + vec3f(0.0, 0.33, 0.67));
        return (0.52 + 0.48 * cos(phase)) * (0.85 + 0.45 * clamp(e, 0.0, 1.5));
    }
}

@vertex
fn vs_main(@builtin(vertex_index) vid: u32, @builtin(instance_index) iid: u32) -> VSOut {
    var quad = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f( 1.0, -1.0), vec2f( 1.0,  1.0),
        vec2f(-1.0, -1.0), vec2f( 1.0,  1.0), vec2f(-1.0,  1.0)
    );
    let corner = quad[vid];
    let p = particles[iid];

    let speed = length(p.vel);
    let baseSize = (0.0022 + 0.0024 * clamp(p.energy, 0.0, 1.5)) * u.particleScale;

    // Velocity-aligned stretch for silky motion trails
    var dir = vec2f(1.0, 0.0);
    if (speed > 0.02) {
        dir = p.vel / speed;
    }
    let perp = vec2f(-dir.y, dir.x);
    let stretch = 1.0 + clamp(speed * 2.2, 0.0, 4.2);

    let offset = (dir * (corner.x * baseSize * stretch) + perp * (corner.y * baseSize));
    let worldPos = (p.pos + offset) * 0.84;

    // Fit world space cleanly into NDC between top/bottom HUD bars
    let ndc = vec2f(worldPos.x / max(u.aspect, 0.5), worldPos.y + 0.02);

    let colorT = clamp(p.band * 0.55 + length(p.pos) * 0.58 + speed * 0.16, 0.0, 1.0);
    let hdrGain = 0.018 + 0.042 * p.energy;

    var out: VSOut;
    out.pos = vec4f(ndc, 0.0, 1.0);
    out.localUV = corner;
    out.color = paletteColor(u.palette, colorT, p.energy) * hdrGain;
    out.alpha = clamp(0.45 + 0.55 * p.energy, 0.0, 1.0);
    return out;
}

@fragment
fn fs_main(in: VSOut) -> @location(0) vec4f {
    let r2 = dot(in.localUV, in.localUV);
    if (r2 > 1.0) { discard; }
    let glow = exp(-r2 * 4.2);
    return vec4f(in.color * glow, in.alpha * glow);
}
)";

constexpr uint32_t kColCyan    = 0xFF00E5FF;
constexpr uint32_t kColMagenta = 0xFFE040FB;
constexpr uint32_t kColGold    = 0xFFFFCA28;
constexpr uint32_t kColGreen   = 0xFF00E676;
constexpr uint32_t kColText    = 0xFFEAF2FF;
constexpr uint32_t kColMuted   = 0xFF8CA0BC;

} // namespace

CymaticsGpuDemo::CymaticsGpuDemo(mgfx::Context& ctx)
    : ctx_(ctx)
    , window_(ctx.windows()[0])
    , lastFrameTime_(std::chrono::high_resolution_clock::now())
{
    dialogs_ = std::make_unique<mgfx::dialogs::DialogContext>(getNativeWin(window_->sdlWindow()));

    auto fontMgr = mgfx::getFontManager();
    auto boldTf = fontMgr->matchFamilyStyle("Segoe UI", SkFontStyle::Bold());
    if (!boldTf) boldTf = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Bold());
    auto regTf = fontMgr->matchFamilyStyle("Segoe UI", SkFontStyle::Normal());
    if (!regTf) regTf = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    auto monoTf = fontMgr->matchFamilyStyle("Consolas", SkFontStyle::Normal());
    if (!monoTf) monoTf = fontMgr->matchFamilyStyle("Menlo", SkFontStyle::Normal());
    if (!monoTf) monoTf = regTf;

    fontTitle_ = SkFont(boldTf, 16.0f);
    fontSmall_ = SkFont(regTf, 10.0f);
    fontMono_  = SkFont(monoTf, 10.5f);

    for (size_t i = 0; i < kFFTSize; ++i) {
        hann_[i] = 0.5f * (1.0f - std::cos(static_cast<float>(2.0 * M_PI * i) / static_cast<float>(kFFTSize - 1)));
    }

    initGpuResources();

    int pw = std::max(64, window_->pixelWidth());
    int ph = std::max(64, window_->pixelHeight());
    offscreen_ = mgfx::Offscreen3DTexture::Create(
        ctx_.device(), ctx_.queue(), pw, ph, WGPUTextureFormat_BGRA8Unorm, false, 1);
    bloom_ = mgfx::BloomEffect::Create(ctx_.device(), ctx_.queue(), pw, ph, 1);
    if (bloom_) {
        mgfx::BloomConfig cfg;
        cfg.threshold = 0.65f;
        cfg.intensity = 1.45f;
        cfg.blurPasses = 5;
        cfg.enableToneMapping = true;
        cfg.enableGammaCorrection = true;
        bloom_->setConfig(cfg);
    }

#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });
}

CymaticsGpuDemo::~CymaticsGpuDemo() {
    bloom_.reset();
    offscreen_.reset();
    releaseGpuResources();
}

void CymaticsGpuDemo::initGpuResources() {
    WGPUDevice device = ctx_.device();
    WGPUQueue queue = ctx_.queue();

    // Initialize 131,072 particles uniformly in circular resonant plate
    std::vector<ParticleGPU> initParticles(kNumParticles);
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
    for (uint32_t i = 0; i < kNumParticles; ++i) {
        float ang = dist01(rng) * static_cast<float>(2.0 * M_PI);
        float rad = std::sqrt(dist01(rng)) * 0.82f;
        auto& pt = initParticles[i];
        pt.pos[0] = std::cos(ang) * rad;
        pt.pos[1] = std::sin(ang) * rad;
        pt.vel[0] = 0.0f;
        pt.vel[1] = 0.0f;
        pt.energy = 0.4f;
        pt.seed = dist01(rng);
        pt.band = static_cast<float>(i % kNumBands) / static_cast<float>(kNumBands - 1);
        pt.pad = 0.0f;
    }

    WGPUBufferDescriptor pbDesc = {};
    pbDesc.label = wgpuStr("Cymatics Particle Buffer");
    pbDesc.size = initParticles.size() * sizeof(ParticleGPU);
    pbDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    particleBuffer_ = wgpuDeviceCreateBuffer(device, &pbDesc);
    wgpuQueueWriteBuffer(queue, particleBuffer_, 0, initParticles.data(), pbDesc.size);

    WGPUBufferDescriptor ubDesc = {};
    ubDesc.label = wgpuStr("Cymatics Sim Uniforms");
    ubDesc.size = sizeof(SimUniformsGPU);
    ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    simUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

    WGPUBufferDescriptor sbDesc = {};
    sbDesc.label = wgpuStr("Cymatics Spectrum Uniforms");
    sbDesc.size = kNumBands * sizeof(float);
    sbDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    spectrumBuffer_ = wgpuDeviceCreateBuffer(device, &sbDesc);

    // ── Compute Pipeline ──────────────────────────────────────────────────────
    {
        WGPUShaderSourceWGSL wgsl = {};
        wgsl.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgsl.code = wgpuStr(kComputeWGSL);
        WGPUShaderModuleDescriptor md = {};
        md.nextInChain = &wgsl.chain;
        md.label = wgpuStr("Cymatics Compute Shader");
        WGPUShaderModule mod = wgpuDeviceCreateShaderModule(device, &md);

        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Compute;
        entries[0].buffer.type = WGPUBufferBindingType_Storage;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Compute;
        entries[1].buffer.type = WGPUBufferBindingType_Uniform;
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Compute;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        computeBgl_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &computeBgl_;
        WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUComputePipelineDescriptor cpDesc = {};
        cpDesc.label = wgpuStr("Cymatics Compute Pipeline");
        cpDesc.layout = pl;
        cpDesc.compute.module = mod;
        cpDesc.compute.entryPoint = wgpuStr("cs_main");
        computePipeline_ = wgpuDeviceCreateComputePipeline(device, &cpDesc);

        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0; bgEntries[0].buffer = particleBuffer_; bgEntries[0].size = pbDesc.size;
        bgEntries[1].binding = 1; bgEntries[1].buffer = simUniformBuffer_; bgEntries[1].size = sizeof(SimUniformsGPU);
        bgEntries[2].binding = 2; bgEntries[2].buffer = spectrumBuffer_; bgEntries[2].size = kNumBands * sizeof(float);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = computeBgl_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        computeBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        wgpuPipelineLayoutRelease(pl);
        wgpuShaderModuleRelease(mod);
    }

    // ── HDR Additive Particle Render Pipeline (Targets BloomEffect RGBA16F + Depth24Plus)
    {
        WGPUShaderSourceWGSL wgsl = {};
        wgsl.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgsl.code = wgpuStr(kRenderWGSL);
        WGPUShaderModuleDescriptor md = {};
        md.nextInChain = &wgsl.chain;
        md.label = wgpuStr("Cymatics Render Shader");
        WGPUShaderModule mod = wgpuDeviceCreateShaderModule(device, &md);

        WGPUBindGroupLayoutEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex;
        entries[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[1].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 2;
        bglDesc.entries = entries;
        renderBgl_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &renderBgl_;
        WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUBlendState additive = {};
        additive.color.srcFactor = WGPUBlendFactor_One;
        additive.color.dstFactor = WGPUBlendFactor_One;
        additive.color.operation = WGPUBlendOperation_Add;
        additive.alpha.srcFactor = WGPUBlendFactor_One;
        additive.alpha.dstFactor = WGPUBlendFactor_One;
        additive.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = mgfx::BloomEffect::kHDRFormat;
        colorTarget.blend = &additive;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState frag = {};
        frag.module = mod;
        frag.entryPoint = wgpuStr("fs_main");
        frag.targetCount = 1;
        frag.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;
        depthState.depthCompare = WGPUCompareFunction_Always;

        WGPURenderPipelineDescriptor rpDesc = {};
        rpDesc.label = wgpuStr("Cymatics Particle Render Pipeline");
        rpDesc.layout = pl;
        rpDesc.vertex.module = mod;
        rpDesc.vertex.entryPoint = wgpuStr("vs_main");
        rpDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        rpDesc.primitive.cullMode = WGPUCullMode_None;
        rpDesc.depthStencil = &depthState;
        rpDesc.multisample.count = 1;
        rpDesc.multisample.mask = ~0u;
        rpDesc.fragment = &frag;
        renderPipeline_ = wgpuDeviceCreateRenderPipeline(device, &rpDesc);

        WGPUBindGroupEntry bgEntries[2] = {};
        bgEntries[0].binding = 0; bgEntries[0].buffer = particleBuffer_; bgEntries[0].size = pbDesc.size;
        bgEntries[1].binding = 1; bgEntries[1].buffer = simUniformBuffer_; bgEntries[1].size = sizeof(SimUniformsGPU);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = renderBgl_;
        bgDesc.entryCount = 2;
        bgDesc.entries = bgEntries;
        renderBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        wgpuPipelineLayoutRelease(pl);
        wgpuShaderModuleRelease(mod);
    }
}

void CymaticsGpuDemo::releaseGpuResources() {
    if (renderBindGroup_) wgpuBindGroupRelease(renderBindGroup_);
    if (renderBgl_) wgpuBindGroupLayoutRelease(renderBgl_);
    if (renderPipeline_) wgpuRenderPipelineRelease(renderPipeline_);
    if (computeBindGroup_) wgpuBindGroupRelease(computeBindGroup_);
    if (computeBgl_) wgpuBindGroupLayoutRelease(computeBgl_);
    if (computePipeline_) wgpuComputePipelineRelease(computePipeline_);
    if (spectrumBuffer_) wgpuBufferRelease(spectrumBuffer_);
    if (simUniformBuffer_) wgpuBufferRelease(simUniformBuffer_);
    if (particleBuffer_) wgpuBufferRelease(particleBuffer_);
}

void CymaticsGpuDemo::updateAudioAnalysis(float dt) {
    audio_.pumpIfSilent(dt);
    audio_.readRecentAudio(audioL_.data(), audioR_.data(), kFFTSize);

    for (size_t i = 0; i < kFFTSize; ++i) {
        fftIn_[i] = 0.5f * (audioL_[i] + audioR_[i]) * hann_[i];
    }
    fft_.fft(fftIn_.data(), fftOut_.data());

    const float scale = 2.0f / static_cast<float>(kFFTSize);
    float bassSum = 0.0f, midSum = 0.0f, trebSum = 0.0f;
    float weightSum = 0.0f, centroidSum = 0.0f;

    for (size_t b = 0; b < kNumBands; ++b) {
        float t0 = static_cast<float>(b) / static_cast<float>(kNumBands);
        float t1 = static_cast<float>(b + 1) / static_cast<float>(kNumBands);
        float hz0 = 30.0f * std::pow(16000.0f / 30.0f, t0);
        float hz1 = 30.0f * std::pow(16000.0f / 30.0f, t1);
        int i0 = std::clamp(static_cast<int>(hz0 * static_cast<float>(kFFTSize) / static_cast<float>(cymatics::kSampleRate)), 1, static_cast<int>(kFFTSize / 2) - 1);
        int i1 = std::clamp(static_cast<int>(hz1 * static_cast<float>(kFFTSize) / static_cast<float>(cymatics::kSampleRate)), i0, static_cast<int>(kFFTSize / 2) - 1);

        float peak = 0.0f;
        for (int i = i0; i <= i1; ++i) {
            peak = std::max(peak, std::abs(fftOut_[static_cast<size_t>(i)]) * scale);
        }
        float db = 20.0f * std::log10(std::max(peak, 1e-5f));
        float norm = std::clamp((db + 64.0f) / 56.0f, 0.0f, 1.0f);
        norm = std::pow(norm, 1.25f);

        float rate = (norm > bandsSmooth_[b]) ? std::min(1.0f, dt * 30.0f) : std::min(1.0f, dt * 8.5f);
        bandsSmooth_[b] += (norm - bandsSmooth_[b]) * rate;

        if (b < 14) bassSum += bandsSmooth_[b];
        else if (b < 38) midSum += bandsSmooth_[b];
        else trebSum += bandsSmooth_[b];

        weightSum += bandsSmooth_[b];
        centroidSum += bandsSmooth_[b] * t0;
    }

    bassEnergy_ = bassSum / 14.0f;
    midEnergy_ = midSum / 24.0f;
    trebleEnergy_ = trebSum / 26.0f;
    spectralCentroid_ = (weightSum > 0.01f) ? (centroidSum / weightSum) : 0.35f;

    // Beat transient detection
    float bassDelta = bassEnergy_ - prevBass_;
    prevBass_ = bassEnergy_;
    if (bassDelta > 0.08f) {
        beatPulse_ = std::min(1.0f, beatPulse_ + bassDelta * 3.8f);
    }
    beatPulse_ = std::max(0.0f, beatPulse_ - dt * 3.2f);

    // Cycle harmonic Chladni resonance eigenmodes (n, m) periodically or on strong beats
    static const std::pair<float, float> modes[] = {
        {3.0f, 5.0f}, {2.0f, 7.0f}, {4.0f, 7.0f}, {3.0f, 8.0f},
        {5.0f, 8.0f}, {2.0f, 5.0f}, {4.0f, 9.0f}, {3.0f, 6.0f}
    };
    chladniTimer_ += dt;
    if (chladniTimer_ > 3.6f || (chladniTimer_ > 1.8f && beatPulse_ > 0.72f)) {
        chladniTimer_ = 0.0f;
        chladniStep_ = (chladniStep_ + 1) % 8;
        chladniTargetN_ = modes[chladniStep_].first;
        chladniTargetM_ = modes[chladniStep_].second;
    }
    chladniN_ += (chladniTargetN_ - chladniN_) * std::min(1.0f, dt * 2.2f);
    chladniM_ += (chladniTargetM_ - chladniM_) * std::min(1.0f, dt * 2.2f);
}

void CymaticsGpuDemo::dispatchCompute(float dt, float aspect) {
    SimUniformsGPU u{};
    u.dt = dt;
    u.time = elapsedTime_;
    u.aspect = aspect;
    u.mode = static_cast<uint32_t>(fieldMode_);
    u.bass = bassEnergy_;
    u.mid = midEnergy_;
    u.treble = trebleEnergy_;
    u.beat = beatPulse_;
    u.chladniN = chladniN_;
    u.chladniM = chladniM_;
    u.palette = static_cast<uint32_t>(palette_);
    u.mouseMode = mouseForceMode_;
    u.mouseX = (mouseX_ / std::max(logicalW_, 1.0f)) * 2.0f - 1.0f;
    u.mouseY = 1.0f - (mouseY_ / std::max(logicalH_, 1.0f)) * 2.0f;
    u.centroid = spectralCentroid_;
    u.particleScale = 1.0f;

    wgpuQueueWriteBuffer(ctx_.queue(), simUniformBuffer_, 0, &u, sizeof(u));
    wgpuQueueWriteBuffer(ctx_.queue(), spectrumBuffer_, 0, bandsSmooth_.data(), kNumBands * sizeof(float));

    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, nullptr);
    wgpuComputePassEncoderSetPipeline(pass, computePipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, computeBindGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, (kNumParticles + 255u) / 256u, 1, 1);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);
}

void CymaticsGpuDemo::drawTextLeft(SkCanvas* canvas, const char* s, float x, float y, const SkFont& f, uint32_t c) {
    SkPaint p; p.setAntiAlias(true); p.setColor(c);
    canvas->drawString(s, x, y, f, p);
}

void CymaticsGpuDemo::drawTextRight(SkCanvas* canvas, const char* s, float rx, float y, const SkFont& f, uint32_t c) {
    SkPaint p; p.setAntiAlias(true); p.setColor(c);
    float tw = f.measureText(s, std::strlen(s), SkTextEncoding::kUTF8);
    canvas->drawString(s, rx - tw, y, f, p);
}

void CymaticsGpuDemo::drawTextCentered(SkCanvas* canvas, const char* s, float cx, float y, const SkFont& f, uint32_t c) {
    SkPaint p; p.setAntiAlias(true); p.setColor(c);
    float tw = f.measureText(s, std::strlen(s), SkTextEncoding::kUTF8);
    canvas->drawString(s, cx - tw * 0.5f, y, f, p);
}

void CymaticsGpuDemo::drawPill(SkCanvas* canvas, const Pill& p, bool hovered) {
    SkRRect rr = SkRRect::MakeRectXY(p.bounds, 5.0f, 5.0f);
    SkPaint bg; bg.setAntiAlias(true);
    bg.setColor(p.active ? withAlpha(p.accent, 52) : (hovered ? 0xCC1E2C45 : 0xB80E1624));
    canvas->drawRRect(rr, bg);
    SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style);
    br.setColor(p.active ? p.accent : (hovered ? 0xFF4C6590 : 0x99263854));
    canvas->drawRRect(rr, br);
    drawTextCentered(canvas, p.label.c_str(), p.bounds.centerX(), p.bounds.centerY() + 3.5f,
                     fontSmall_, p.active ? 0xFFFFFFFF : kColMuted);
}

void CymaticsGpuDemo::computeHudLayout(float w, float h) {
    logicalW_ = w;
    logicalH_ = h;
    topBarRect_ = SkRect::MakeXYWH(14.0f, 12.0f, w - 28.0f, 44.0f);
    bottomBarRect_ = SkRect::MakeXYWH(14.0f, h - 78.0f, w - 28.0f, 64.0f);
    miniSpecRect_ = SkRect::MakeXYWH(bottomBarRect_.left() + 14.0f, bottomBarRect_.top() + 10.0f, 240.0f, 44.0f);

    pills_.clear();
    if (!showHud_) return;

    // Top bar: 4 Physics Field Modes + 4 Color Palettes + Bloom toggle
    const char* modeLabels[4] = {"1: CHLADNI", "2: CURL NEBULA", "3: ATTRACTOR", "4: FERROFLUID"};
    float px = topBarRect_.left() + 216.0f;
    float py = topBarRect_.top() + 9.0f;
    for (int i = 0; i < 4; ++i) {
        float pw = (i == 1) ? 112.0f : 96.0f;
        pills_.push_back({"mode", i, modeLabels[i], SkRect::MakeXYWH(px, py, pw, 26.0f), fieldMode_ == i, kColCyan});
        px += pw + 6.0f;
    }

    // Right side of top bar: Palette & Bloom & Hide HUD
    const char* palNames[4] = {"PAL: BIO", "PAL: SOLAR", "PAL: AURORA", "PAL: PRISM"};
    float rx = topBarRect_.right() - 12.0f;
    pills_.push_back({"hud", 0, "HUD [H]", SkRect::MakeXYWH(rx - 64.0f, py, 64.0f, 26.0f), true, kColMuted});
    rx -= 70.0f;
    pills_.push_back({"bloom", 0, bloomEnabled_ ? "BLOOM ON" : "BLOOM OFF",
                      SkRect::MakeXYWH(rx - 80.0f, py, 80.0f, 26.0f), bloomEnabled_, kColGold});
    rx -= 86.0f;
    pills_.push_back({"palette", 0, palNames[palette_],
                      SkRect::MakeXYWH(rx - 94.0f, py, 94.0f, 26.0f), true, kColMagenta});

    // Bottom bar right: Audio modes + Audio mute
    int am = audio_.mode.load(std::memory_order_relaxed);
    const char* aLabels[4] = {"PULSE", "AMBIENT", "BREAK", "OPEN FILE..."};
    float bx = bottomBarRect_.right() - 14.0f;
    bool muted = audio_.muted.load(std::memory_order_relaxed);
    float bpy = bottomBarRect_.top() + 19.0f;
    pills_.push_back({"mute", 0, muted ? "MUTED" : "AUDIO ON",
                      SkRect::MakeXYWH(bx - 78.0f, bpy, 78.0f, 26.0f), !muted, kColGreen});
    bx -= 86.0f;
    for (int i = 3; i >= 0; --i) {
        float aw = (i == 3) ? 84.0f : 66.0f;
        pills_.push_back({"audio", i, aLabels[i],
                          SkRect::MakeXYWH(bx - aw, bpy, aw, 26.0f), am == i, kColCyan});
        bx -= aw + 5.0f;
    }
}

void CymaticsGpuDemo::drawHud(SkCanvas* canvas, float /*w*/, float /*h*/) {
    if (!showHud_) return;

    auto drawGlassBar = [&](const SkRect& r) {
        SkRRect rr = SkRRect::MakeRectXY(r, 10.0f, 10.0f);
        SkPaint bg; bg.setAntiAlias(true); bg.setColor(0xB8080D18);
        canvas->drawRRect(rr, bg);
        SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style); br.setColor(0x88294066);
        canvas->drawRRect(rr, br);
    };

    drawGlassBar(topBarRect_);
    drawGlassBar(bottomBarRect_);

    // Top bar brand
    SkPaint dot; dot.setAntiAlias(true); dot.setColor(kColCyan);
    canvas->drawCircle(topBarRect_.left() + 18.0f, topBarRect_.centerY(), 4.5f, dot);
    drawTextLeft(canvas, "CYMATICS", topBarRect_.left() + 30.0f, topBarRect_.centerY() + 5.5f, fontTitle_, kColText);
    drawTextLeft(canvas, "131K WEBGPU", topBarRect_.left() + 118.0f, topBarRect_.centerY() + 4.0f, fontMono_, kColCyan);

    // Bottom bar: Live 48-bar mini FFT spectrum
    SkRRect srr = SkRRect::MakeRectXY(miniSpecRect_, 6.0f, 6.0f);
    SkPaint sbg; sbg.setAntiAlias(true); sbg.setColor(0xA0050912);
    canvas->drawRRect(srr, sbg);
    const int bars = 48;
    float bw = (miniSpecRect_.width() - 10.0f) / static_cast<float>(bars);
    SkPaint barP; barP.setAntiAlias(true);
    for (int i = 0; i < bars; ++i) {
        float v = bandsSmooth_[static_cast<size_t>((i * static_cast<int>(kNumBands)) / bars)];
        float bh = std::max(2.0f, v * (miniSpecRect_.height() - 8.0f));
        float bx = miniSpecRect_.left() + 5.0f + static_cast<float>(i) * bw;
        barP.setColor(i < 12 ? kColCyan : (i < 32 ? kColMagenta : kColGold));
        canvas->drawRoundRect(SkRect::MakeXYWH(bx, miniSpecRect_.bottom() - 4.0f - bh, bw - 1.5f, bh),
                              1.2f, 1.2f, barP);
    }

    // Energy meters: SUB / MID / AIR + Telemetry
    float ex = miniSpecRect_.right() + 18.0f;
    auto drawMiniGauge = [&](const char* lbl, float val, uint32_t col, float gy) {
        drawTextLeft(canvas, lbl, ex, gy + 8.0f, fontSmall_, kColMuted);
        SkRect tr = SkRect::MakeXYWH(ex + 32.0f, gy + 1.0f, 88.0f, 7.0f);
        SkPaint bg; bg.setAntiAlias(true); bg.setColor(0xFF141E30);
        canvas->drawRoundRect(tr, 3.5f, 3.5f, bg);
        SkPaint fg; fg.setAntiAlias(true); fg.setColor(col);
        canvas->drawRoundRect(SkRect::MakeXYWH(tr.left(), tr.top(), tr.width() * std::clamp(val, 0.0f, 1.0f), tr.height()),
                              3.5f, 3.5f, fg);
    };
    drawMiniGauge("SUB", bassEnergy_, kColCyan, bottomBarRect_.top() + 12.0f);
    drawMiniGauge("MID", midEnergy_, kColMagenta, bottomBarRect_.top() + 27.0f);
    drawMiniGauge("AIR", trebleEnergy_, kColGold, bottomBarRect_.top() + 42.0f);

    // Info telemetry in center of bottom bar
    float infoX = ex + 138.0f;
    char modeInfo[96];
    if (fieldMode_ == 0) {
        std::snprintf(modeInfo, sizeof(modeInfo), "MODE (n=%.1f, m=%.1f)  |  131,072 PARTICLES  |  %.0f FPS",
                      chladniN_, chladniM_, fpsSmooth_);
    } else {
        std::snprintf(modeInfo, sizeof(modeInfo), "WEBGPU COMPUTE + HDR BLOOM  |  131,072 PARTICLES  |  %.0f FPS",
                      fpsSmooth_);
    }
    drawTextLeft(canvas, modeInfo, infoX, bottomBarRect_.top() + 26.0f, fontMono_, kColText);
    drawTextLeft(canvas, "LEFT-DRAG: VORTEX  |  RIGHT-DRAG: REPEL  |  KEYS 1-4: FIELD  |  C: PALETTE  |  DROP AUDIO",
                 infoX, bottomBarRect_.top() + 46.0f, fontSmall_, kColMuted);

    for (const auto& p : pills_) {
        drawPill(canvas, p, p.bounds.contains(mouseX_, mouseY_));
    }
}

void CymaticsGpuDemo::onRender(SkCanvas* canvas) {
    auto now = std::chrono::high_resolution_clock::now();
    float dt = std::clamp(std::chrono::duration<float>(now - lastFrameTime_).count(), 0.001f, 0.05f);
    lastFrameTime_ = now;
    elapsedTime_ += dt;
    fpsSmooth_ = fpsSmooth_ * 0.92f + (1.0f / dt) * 0.08f;

    int pw = canvas->imageInfo().width();
    int ph = canvas->imageInfo().height();
    const float scale = window_->effectiveScale();
    const float lw = static_cast<float>(pw) / scale;
    const float lh = static_cast<float>(ph) / scale;
    const float aspect = static_cast<float>(std::max(pw, 1)) / static_cast<float>(std::max(ph, 1));

    if (offscreen_->width() != pw || offscreen_->height() != ph) {
        offscreen_->resize(pw, ph);
    }
    if (bloom_ && (bloom_->width() != pw || bloom_->height() != ph)) {
        bloom_->resize(pw, ph);
    }

    updateAudioAnalysis(dt);
    dispatchCompute(dt, aspect);

    // Render HDR 131K particles through BloomEffect into Offscreen3DTexture
    if (bloom_) {
        auto cfg = bloom_->config();
        cfg.intensity = bloomEnabled_ ? (1.35f + beatPulse_ * 0.55f) : 0.0f;
        bloom_->setConfig(cfg);
    }

    offscreen_->render(
        [&](WGPURenderPassEncoder outPass, int /*w*/, int /*h*/) {
            if (bloom_) {
                bloom_->render(
                    [&](WGPURenderPassEncoder hdrPass, int /*bw*/, int /*bh*/) {
                        wgpuRenderPassEncoderSetPipeline(hdrPass, renderPipeline_);
                        wgpuRenderPassEncoderSetBindGroup(hdrPass, 0, renderBindGroup_, 0, nullptr);
                        wgpuRenderPassEncoderDraw(hdrPass, 6, kNumParticles, 0, 0);
                    },
                    outPass,
                    WGPUTextureFormat_BGRA8Unorm
                );
            }
        },
        0.008f, 0.010f, 0.022f, 1.0f
    );

    // Composite zero-copy WebGPU texture into Skia Graphite canvas
    if (auto* recorder = window_->graphiteRecorder()) {
        if (auto img = offscreen_->makeImage(recorder)) {
            canvas->drawImage(img, 0, 0, SkSamplingOptions(SkFilterMode::kLinear));
        }
    }

    // Draw minimalist translucent Skia HUD on top
    canvas->save();
    canvas->scale(scale, scale);
    computeHudLayout(lw, lh);
    drawHud(canvas, lw, lh);
    canvas->restore();
}

void CymaticsGpuDemo::openAudioFileDialog() {
    if (!dialogs_) return;
    auto path = dialogs_->promptForFile(mgfx::dialogs::FileDialogMode::Open, "wav;mp3;ogg;flac");
    if (path && !path->empty()) {
        audio_.loadAudioFile(path->string());
    }
}

void CymaticsGpuDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::DropFile:
            if (event.drop.data && event.drop.data[0]) {
                audio_.loadAudioFile(event.drop.data);
            }
            break;

        case mgfx::Event::Type::MouseMotion:
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
            break;

        case mgfx::Event::Type::MouseButtonDown: {
            float x = event.button.x;
            float y = event.button.y;
            mouseX_ = x; mouseY_ = y;

            if (event.button.button == 1 && showHud_) {
                for (const auto& p : pills_) {
                    if (p.bounds.contains(x, y)) {
                        if (p.group == "mode") fieldMode_ = p.index;
                        else if (p.group == "palette") palette_ = (palette_ + 1) % 4;
                        else if (p.group == "bloom") bloomEnabled_ = !bloomEnabled_;
                        else if (p.group == "hud") showHud_ = !showHud_;
                        else if (p.group == "mute") audio_.muted.store(!audio_.muted.load(std::memory_order_relaxed), std::memory_order_relaxed);
                        else if (p.group == "audio") {
                            if (p.index == 3) openAudioFileDialog();
                            else audio_.mode.store(p.index, std::memory_order_relaxed);
                        }
                        return;
                    }
                }
            }
            if (event.button.button == 1) mouseForceMode_ = 1;
            else if (event.button.button == 3) mouseForceMode_ = -1;
            break;
        }

        case mgfx::Event::Type::MouseButtonUp:
            mouseForceMode_ = 0;
            break;

        case mgfx::Event::Type::KeyDown: {
            if (event.key.repeat) break;
            auto uk = static_cast<uint32_t>(event.key.keycode);
            if (uk >= SDLK_1 && uk <= SDLK_4) fieldMode_ = static_cast<int>(uk - SDLK_1);
            else if (uk == SDLK_C) palette_ = (palette_ + 1) % 4;
            else if (uk == SDLK_B) bloomEnabled_ = !bloomEnabled_;
            else if (uk == SDLK_H) showHud_ = !showHud_;
            else if (uk == SDLK_M) audio_.muted.store(!audio_.muted.load(std::memory_order_relaxed), std::memory_order_relaxed);
            break;
        }

        default:
            break;
    }
}
