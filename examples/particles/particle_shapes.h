#pragma once

#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_bloom.h>
#include <mgfx/mgfx_postprocess.h>
#include <mgfx/mgfx_postprocess_effects.h>
#include <webgpu/webgpu.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#include <cmath>

#ifdef MGFX_HAS_JS
#include <jsengine/engine.h>
#include <jsengine/context.h>
#include <jsengine/value.h>
#endif
#include <cstring>
#include <sstream>
#include <vector>
#include <random>
#include <algorithm>

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPathMeasure.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkFontTypes.h"
#include "include/core/SkTypeface.h"
#include "include/utils/SkParsePath.h"
#include "include/utils/SkTextUtils.h"
#include <mgfx/mgfx_fonts.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

inline WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Orbit controls for 3D camera - simplified inline version
class ParticleOrbitControls {
public:
    void setDistance(float d) { distance_ = std::clamp(d, minDist_, maxDist_); }
    void setYaw(float y) { yaw_ = y; }
    void setPitch(float p) { pitch_ = std::clamp(p, -1.4f, 1.4f); }
    float distance() const { return distance_; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }

    glm::vec3 getPosition() const {
        float x = distance_ * std::cos(pitch_) * std::sin(yaw_);
        float y = distance_ * std::sin(pitch_);
        float z = distance_ * std::cos(pitch_) * std::cos(yaw_);
        return glm::vec3(x, y, z);
    }

    glm::mat4 getViewProjectionMatrix(float aspect, float fov, float near, float far) const {
        glm::vec3 pos = getPosition();
        glm::mat4 view = glm::lookAt(pos, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 proj = glm::perspective(glm::radians(fov), aspect, near, far);
        return proj * view;
    }

    bool onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1) { dragging_ = true; return true; }
                break;
            case mgfx::Event::Type::MouseButtonUp:
                if (event.button.button == 1) { dragging_ = false; return true; }
                break;
            case mgfx::Event::Type::MouseMotion:
                if (dragging_) {
                    yaw_ -= event.motion.xrel * 0.005f;
                    pitch_ -= event.motion.yrel * 0.005f;
                    pitch_ = std::clamp(pitch_, -1.4f, 1.4f);
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseWheel:
                distance_ -= event.wheel.y * 0.3f;
                distance_ = std::clamp(distance_, minDist_, maxDist_);
                return true;
            default:
                break;
        }
        return false;
    }

private:
    float distance_ = 5.0f;
    float yaw_ = 0.0f;
    float pitch_ = 0.3f;
    float minDist_ = 2.0f;
    float maxDist_ = 15.0f;
    bool dragging_ = false;
};

class ParticleShapes {
public:
    explicit ParticleShapes(mgfx::Context& ctx)
        : ctx_(ctx)
        , window_(ctx.windows()[0])
        , rng_(std::random_device{}())
    {
        orbitControls_.setDistance(5.0f);
        orbitControls_.setPitch(0.3f);

        targetData_.resize(kMaxParticles, ParticleTarget{});
        initialData_.resize(kMaxParticles);

        createBuffers();
        createComputePipeline();
        createRenderPipeline();
        initializeParticles();

        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        bloom_ = mgfx::BloomEffect::Create(ctx_.device(), ctx_.queue(), w, h, sampleCount_);
        if (bloom_) {
            bloom_->setConfig(bloomConfig_);
        }

        // Post-processing pipeline (CRT, vignette, etc.)
        postProcess_ = mgfx::PostProcessPipeline::Create(
            ctx_.device(), ctx_.queue(), w, h, window_->surfaceFormat());
        if (postProcess_) {
            // Add effects (all disabled by default)
            auto crt = mgfx::createEffect("crt");
            if (crt) { crt->setEnabled(false); postProcess_->addEffect(std::move(crt)); }
            auto vignette = mgfx::createEffect("vignette");
            if (vignette) { vignette->setEnabled(false); postProcess_->addEffect(std::move(vignette)); }
            auto filmgrain = mgfx::createEffect("filmgrain");
            if (filmgrain) { filmgrain->setEnabled(false); postProcess_->addEffect(std::move(filmgrain)); }
            auto pixelate = mgfx::createEffect("pixelate");
            if (pixelate) { pixelate->setEnabled(false); postProcess_->addEffect(std::move(pixelate)); }
            auto chromatic = mgfx::createEffect("chromatic");
            if (chromatic) { chromatic->setEnabled(false); postProcess_->addEffect(std::move(chromatic)); }
            auto colorgrade = mgfx::createEffect("colorgrade");
            if (colorgrade) { colorgrade->setEnabled(false); postProcess_->addEffect(std::move(colorgrade)); }
            window_->setPostProcessPipeline(postProcess_.get());
        }
    }

    ~ParticleShapes() {
        if (postProcess_) {
            window_->setPostProcessPipeline(nullptr);
            postProcess_.reset();
        }
        bloom_.reset();
        releaseRenderPipeline();
        releaseComputePipeline();
        releaseBuffers();
    }

    void onUpdate(float deltaTime, bool simulate = true) {
        time_ += deltaTime;
        deltaTime_ = deltaTime;
        waveTime_ += deltaTime * waveSpeedScale_;
        spinTime_ += deltaTime * spinScale_;
        orbitTime_ += deltaTime * orbitScale_;

        // Handle resize
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        if (bloom_ && (w != bloom_->width() || h != bloom_->height())) {
            bloom_->resize(w, h);
            if (postProcess_) postProcess_->resize(w, h);
        }

        // Handle MSAA change
        if (pendingSampleCount_ != sampleCount_) {
            sampleCount_ = pendingSampleCount_;
            if (bloom_) bloom_->setSampleCount(sampleCount_);
            releaseRenderPipeline();
            createRenderPipeline();
        }

        // Handle particle count change
        if (pendingParticleCount_ != particleCount_) {
            particleCount_ = pendingParticleCount_;
            releaseComputeBindGroup();
            releaseBuffers();
            createBuffers();
            createComputeBindGroup();
            recreateRenderBindGroup();
            initializeParticles();
        }

        // Pass time to postprocess for animated effects (CRT flicker, film grain)
        window_->setPostProcessTime(time_);

        updateSimParams();
        if (simulate) runComputePass();
        updateRenderUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) {
        if (!bloom_) return;

        // If postprocess is active, render bloom into the scene texture
        // Otherwise render directly to the provided encoder
        WGPUTextureFormat targetFormat = window_->surfaceFormat();
        if (postProcess_ && postProcess_->isEnabled()) {
            WGPUTexture sceneTex = postProcess_->sceneTexture();
            if (sceneTex) {
                renderToTexture(sceneTex, targetFormat);
                return;
            }
        }

        bloom_->render(
            [this](WGPURenderPassEncoder pass, int width, int height) {
                renderParticles(pass, width, height);
            },
            encoder,
            targetFormat
        );
    }

    // Set custom shape targets from external source (e.g., WebView JS evaluation)
    // Data is a flat array: [x, y, z, r, g, b, x, y, z, r, g, b, ...]
    void setCustomTargets(const float* data, int count) {
        count = std::min(count, particleCount_);
        for (int i = 0; i < count; i++) {
            int off = i * 6;
            targetData_[i].posX = data[off];
            targetData_[i].posY = data[off + 1];
            targetData_[i].posZ = data[off + 2];

            targetData_[i].r = data[off + 3];
            targetData_[i].g = data[off + 4];
            targetData_[i].b = data[off + 5];

        }
        uploadTargets();
    }

    int particleCount() const { return particleCount_; }

    // Evaluate JavaScript shape code directly (no WebView needed)
    // Returns error string, or empty on success
    std::string evaluateShapeCode(const std::string& code) {
#ifdef MGFX_HAS_JS
        auto engine = jsengine::createEngine();
        auto ctx = engine->createContext();

        ctx->eval(code);
        if (ctx->hasException()) {
            std::string err = ctx->getExceptionMessage();
            ctx->clearException();
            return err;
        }

        auto shapeFunc = ctx->getGlobal("shape");
        if (!shapeFunc.isFunction()) {
            return "Code must define a function named 'shape'";
        }

        int count = particleCount_;
        for (int i = 0; i < count; i++) {
            jsengine::Value args[2] = {
                ctx->number(static_cast<double>(i)),
                ctx->number(static_cast<double>(count))
            };

            auto result = shapeFunc.call(std::span<jsengine::Value>(args, 2));

            if (ctx->hasException()) {
                std::string err = ctx->getExceptionMessage();
                ctx->clearException();
                return "Error at particle " + std::to_string(i) + ": " + err;
            }

            targetData_[i].posX = static_cast<float>(result.getProperty("x").toNumber());
            targetData_[i].posY = static_cast<float>(result.getProperty("y").toNumber());
            targetData_[i].posZ = static_cast<float>(result.getProperty("z").toNumber());
            targetData_[i].r = static_cast<float>(result.getProperty("r").toNumber());
            targetData_[i].g = static_cast<float>(result.getProperty("g").toNumber());
            targetData_[i].b = static_cast<float>(result.getProperty("b").toNumber());

            // Optional animation parameters (default to 0 = no animation)
            auto vxProp = result.getProperty("vx");
            auto vyProp = result.getProperty("vy");
            auto vzProp = result.getProperty("vz");
            auto osProp = result.getProperty("orbitSpeed");
            auto orProp = result.getProperty("orbitRadius");
            auto syProp = result.getProperty("spinY");
            auto sxProp = result.getProperty("spinX");
            auto szProp = result.getProperty("spinZ");
            targetData_[i].vx = vxProp.isNumber() ? static_cast<float>(vxProp.toNumber()) : 0.0f;
            targetData_[i].vy = vyProp.isNumber() ? static_cast<float>(vyProp.toNumber()) : 0.0f;
            targetData_[i].vz = vzProp.isNumber() ? static_cast<float>(vzProp.toNumber()) : 0.0f;
            targetData_[i].orbitSpeed = osProp.isNumber() ? static_cast<float>(osProp.toNumber()) : 0.0f;
            targetData_[i].orbitRadius = orProp.isNumber() ? static_cast<float>(orProp.toNumber()) : 0.0f;
            targetData_[i].spinY = syProp.isNumber() ? static_cast<float>(syProp.toNumber()) : 0.0f;
            targetData_[i].spinX = sxProp.isNumber() ? static_cast<float>(sxProp.toNumber()) : 0.0f;
            targetData_[i].spinZ = szProp.isNumber() ? static_cast<float>(szProp.toNumber()) : 0.0f;
            auto wpProp = result.getProperty("wavePhase");
            auto wsProp = result.getProperty("waveSpeed");
            targetData_[i].wavePhase = wpProp.isNumber() ? static_cast<float>(wpProp.toNumber()) : 0.0f;
            targetData_[i].waveSpeed = wsProp.isNumber() ? static_cast<float>(wsProp.toNumber()) : 0.0f;
        }

        uploadTargets();
        return "";
#else
        (void)code;
        return "JavaScript support not enabled";
#endif
    }

    // Set shape from SVG path data using Skia's SkPathMeasure for exact curve sampling
    // pathData: SVG 'd' attribute string(s), separated by newlines for multiple paths
    // color: r,g,b for the shape (0-1)
    // depth: extrude amount in Z (0 = flat)
    std::string setSVGShape(const std::string& pathData, float cr = 1.0f, float cg = 1.0f, float cb = 1.0f, float depth = 0.0f) {
#ifdef MGFX_HAS_GRAPHITE
        // Parse all paths and measure total length
        struct Contour {
            SkPath path;
            float length;
        };
        std::vector<Contour> contours;
        float totalLength = 0.0f;

        // Split on newlines for multiple path strings, or parse as single path
        std::istringstream stream(pathData);
        std::string line;
        while (std::getline(stream, line)) {
            if (line.empty()) continue;
            // Trim whitespace
            auto start = line.find_first_not_of(" \t\r");
            if (start == std::string::npos) continue;
            line = line.substr(start);

            SkPath skPath;
            if (!SkParsePath::FromSVGString(line.c_str(), &skPath)) {
                return "Failed to parse SVG path: " + line.substr(0, 50);
            }

            // Iterate contours in this path
            SkPathMeasure measure(skPath, false);
            do {
                float len = measure.getLength();
                if (len > 0.1f) {
                    SkPathBuilder contourBuilder;
                    measure.getSegment(0, len, &contourBuilder, true);
                    SkPath contourPath = contourBuilder.detach();
                    contours.push_back({contourPath, len});
                    totalLength += len;
                }
            } while (measure.nextContour());
        }

        if (contours.empty() || totalLength < 0.1f) {
            return "No valid paths found in SVG data";
        }

        // Compute bounding box to normalize coordinates
        SkRect bounds = SkRect::MakeEmpty();
        for (const auto& c : contours) {
            bounds.join(c.path.getBounds());
        }

        float bw = bounds.width();
        float bh = bounds.height();
        float scale = (bw > 0 && bh > 0) ? 3.0f / std::max(bw, bh) : 1.0f;
        float cx = bounds.centerX();
        float cy = bounds.centerY();

        // Distribute particles along paths proportional to length
        int count = particleCount_;
        std::uniform_real_distribution<float> jitterDist(-0.02f, 0.02f);
        std::uniform_real_distribution<float> depthDist(-1.0f, 1.0f);

        int particleIdx = 0;
        for (const auto& contour : contours) {
            int numForContour = static_cast<int>(
                static_cast<float>(count) * (contour.length / totalLength));
            if (particleIdx + numForContour > count) {
                numForContour = count - particleIdx;
            }

            SkPathMeasure measure(contour.path, false);

            for (int j = 0; j < numForContour && particleIdx < count; j++, particleIdx++) {
                float t = (numForContour > 1)
                    ? static_cast<float>(j) / static_cast<float>(numForContour - 1)
                    : 0.5f;
                float dist = t * contour.length;

                SkPoint pos;
                if (!measure.getPosTan(dist, &pos, nullptr)) {
                    pos = {cx, cy};
                }

                // Normalize: center and scale to [-1.5, 1.5] range
                float px = (pos.fX - cx) * scale;
                float py = -(pos.fY - cy) * scale; // Flip Y (SVG Y is down)
                float pz = depth > 0 ? depthDist(rng_) * depth : 0.0f;

                // Add slight jitter so particles don't stack perfectly
                px += jitterDist(rng_);
                py += jitterDist(rng_);

                targetData_[particleIdx].posX = px;
                targetData_[particleIdx].posY = py;
                targetData_[particleIdx].posZ = pz;

                targetData_[particleIdx].r = cr;
                targetData_[particleIdx].g = cg;
                targetData_[particleIdx].b = cb;

            }
        }

        // Fill remaining particles (if rounding left some out)
        // Distribute evenly along all paths
        while (particleIdx < count) {
            float globalT = static_cast<float>(particleIdx) / static_cast<float>(count);
            float targetDist = globalT * totalLength;
            float accumulated = 0.0f;
            for (const auto& contour : contours) {
                if (accumulated + contour.length >= targetDist) {
                    float localDist = targetDist - accumulated;
                    SkPathMeasure measure(contour.path, false);
                    SkPoint pos{0, 0};
                    (void)measure.getPosTan(localDist, &pos, nullptr);
                    targetData_[particleIdx].posX = (pos.fX - cx) * scale + jitterDist(rng_);
                    targetData_[particleIdx].posY = -(pos.fY - cy) * scale + jitterDist(rng_);
                    targetData_[particleIdx].posZ = depth > 0 ? depthDist(rng_) * depth : 0.0f;
    
                    targetData_[particleIdx].r = cr;
                    targetData_[particleIdx].g = cg;
                    targetData_[particleIdx].b = cb;
    
                    break;
                }
                accumulated += contour.length;
            }
            particleIdx++;
        }

        uploadTargets();
        return "";
#else
        (void)pathData; (void)cr; (void)cg; (void)cb; (void)depth;
        return "SVG support requires Skia Graphite";
#endif
    }

    // Set shape from text string using Skia font glyph outlines
    // text: the string to render
    // fontFamily: system font family name (empty = default sans-serif)
    // fontSize: font size in points (affects outline detail)
    // cr,cg,cb: color (0-1)
    // depth: extrude amount in Z (0 = flat)
    // filled: if true, fill glyph interiors with particles; if false, outline only
    std::string setTextShape(const std::string& text,
                             const std::string& fontFamily = "",
                             float fontSize = 64.0f,
                             float cr = 1.0f, float cg = 1.0f, float cb = 1.0f,
                             float depth = 0.0f, bool filled = false) {
#ifdef MGFX_HAS_GRAPHITE
        if (text.empty()) return "Text is empty";

        auto fontMgr = mgfx::getFontManager();
        if (!fontMgr) return "Font manager not available";

        // Match font family (nullptr = default)
        const char* family = fontFamily.empty() ? nullptr : fontFamily.c_str();
        sk_sp<SkTypeface> typeface = fontMgr->matchFamilyStyle(family, SkFontStyle::Normal());
        if (!typeface) {
            typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
        }
        if (!typeface) return "No typeface available";

        SkFont font(typeface, fontSize);
        font.setEdging(SkFont::Edging::kAntiAlias);

        // Use SkTextUtils::GetPath to get the full text as a single path
        // with all glyphs correctly positioned
        SkPath textPath;
        SkTextUtils::GetPath(text.c_str(), text.size(), SkTextEncoding::kUTF8,
                             0, 0, font, &textPath);

        if (textPath.isEmpty()) return "No glyph outlines (space-only text?)";

        // Compute bounding box for normalization
        SkRect bounds = textPath.getBounds();
        float bw = bounds.width();
        float bh = bounds.height();
        if (bw < 0.1f && bh < 0.1f) return "Glyph bounds too small";

        float scale = 3.0f / std::max(bw, bh);
        float cx = bounds.centerX();
        float cy = bounds.centerY();

        std::uniform_real_distribution<float> jitterDist(-0.02f, 0.02f);
        std::uniform_real_distribution<float> depthDist(-1.0f, 1.0f);

        int count = particleCount_;
        int particleIdx = 0;

        if (filled) {
            // Filled mode: distribute particles inside glyph shapes
            // Reserve ~20% of particles for outlines to keep edges crisp
            int fillCount = count * 4 / 5;

            // Fill interior via rejection sampling
            std::uniform_real_distribution<float> xDist(bounds.fLeft, bounds.fRight);
            std::uniform_real_distribution<float> yDist(bounds.fTop, bounds.fBottom);

            int maxAttempts = fillCount * 10;
            int attempts = 0;
            while (particleIdx < fillCount && attempts < maxAttempts) {
                float px = xDist(rng_);
                float py = yDist(rng_);
                attempts++;

                if (!textPath.contains(px, py)) continue;

                float nx = (px - cx) * scale;
                float ny = -(py - cy) * scale; // Flip Y
                float nz = depth > 0 ? depthDist(rng_) * depth : 0.0f;

                targetData_[particleIdx].posX = nx + jitterDist(rng_);
                targetData_[particleIdx].posY = ny + jitterDist(rng_);
                targetData_[particleIdx].posZ = nz;

                targetData_[particleIdx].r = cr;
                targetData_[particleIdx].g = cg;
                targetData_[particleIdx].b = cb;

                particleIdx++;
            }

            // Distribute remaining particles along outlines for crisp edges
            std::vector<std::pair<SkPath, float>> contours;
            float totalLength = 0.0f;
            SkPathMeasure measure(textPath, false);
            do {
                float len = measure.getLength();
                if (len > 0.1f) {
                    SkPathBuilder contourBuilder;
                    measure.getSegment(0, len, &contourBuilder, true);
                    SkPath contourPath = contourBuilder.detach();
                    contours.push_back({contourPath, len});
                    totalLength += len;
                }
            } while (measure.nextContour());

            int remaining = count - particleIdx;
            for (const auto& [path, len] : contours) {
                int numForContour = (totalLength > 0)
                    ? static_cast<int>(static_cast<float>(remaining) * (len / totalLength))
                    : 0;
                SkPathMeasure cMeasure(path, false);
                for (int j = 0; j < numForContour && particleIdx < count; j++, particleIdx++) {
                    float t = (numForContour > 1)
                        ? static_cast<float>(j) / static_cast<float>(numForContour - 1)
                        : 0.5f;
                    SkPoint pos;
                    if (!cMeasure.getPosTan(t * len, &pos, nullptr)) continue;

                    targetData_[particleIdx].posX = (pos.fX - cx) * scale + jitterDist(rng_);
                    targetData_[particleIdx].posY = -(pos.fY - cy) * scale + jitterDist(rng_);
                    targetData_[particleIdx].posZ = depth > 0 ? depthDist(rng_) * depth : 0.0f;
    
                    targetData_[particleIdx].r = cr;
                    targetData_[particleIdx].g = cg;
                    targetData_[particleIdx].b = cb;
    
                }
            }
        } else {
            // Outline mode: distribute particles along glyph contours
            struct Contour {
                SkPath path;
                float length;
            };
            std::vector<Contour> contours;
            float totalLength = 0.0f;

            SkPathMeasure measure(textPath, false);
            do {
                float len = measure.getLength();
                if (len > 0.1f) {
                    SkPathBuilder contourBuilder;
                    measure.getSegment(0, len, &contourBuilder, true);
                    SkPath contourPath = contourBuilder.detach();
                    contours.push_back({contourPath, len});
                    totalLength += len;
                }
            } while (measure.nextContour());

            if (contours.empty() || totalLength < 0.1f) {
                return "No measurable contours in glyph outlines";
            }

            for (const auto& contour : contours) {
                int numForContour = static_cast<int>(
                    static_cast<float>(count) * (contour.length / totalLength));
                if (particleIdx + numForContour > count) {
                    numForContour = count - particleIdx;
                }

                SkPathMeasure cMeasure(contour.path, false);

                for (int j = 0; j < numForContour && particleIdx < count; j++, particleIdx++) {
                    float t = (numForContour > 1)
                        ? static_cast<float>(j) / static_cast<float>(numForContour - 1)
                        : 0.5f;
                    float dist = t * contour.length;

                    SkPoint pos;
                    if (!cMeasure.getPosTan(dist, &pos, nullptr)) {
                        pos = {cx, cy};
                    }

                    targetData_[particleIdx].posX = (pos.fX - cx) * scale + jitterDist(rng_);
                    targetData_[particleIdx].posY = -(pos.fY - cy) * scale + jitterDist(rng_);
                    targetData_[particleIdx].posZ = depth > 0 ? depthDist(rng_) * depth : 0.0f;
    
                    targetData_[particleIdx].r = cr;
                    targetData_[particleIdx].g = cg;
                    targetData_[particleIdx].b = cb;
    
                }
            }

            // Fill remaining particles along all contours
            while (particleIdx < count) {
                float globalT = static_cast<float>(particleIdx) / static_cast<float>(count);
                float targetDist = globalT * totalLength;
                float accumulated = 0.0f;
                for (const auto& contour : contours) {
                    if (accumulated + contour.length >= targetDist) {
                        float localDist = targetDist - accumulated;
                        SkPathMeasure cMeasure(contour.path, false);
                        SkPoint pos{0, 0};
                        (void)cMeasure.getPosTan(localDist, &pos, nullptr);
                        targetData_[particleIdx].posX = (pos.fX - cx) * scale + jitterDist(rng_);
                        targetData_[particleIdx].posY = -(pos.fY - cy) * scale + jitterDist(rng_);
                        targetData_[particleIdx].posZ = depth > 0 ? depthDist(rng_) * depth : 0.0f;
        
                        targetData_[particleIdx].r = cr;
                        targetData_[particleIdx].g = cg;
                        targetData_[particleIdx].b = cb;
        
                        break;
                    }
                    accumulated += contour.length;
                }
                particleIdx++;
            }
        }

        // Fill any remaining particles at origin (e.g., if rejection sampling fell short)
        while (particleIdx < count) {
            targetData_[particleIdx].posX = jitterDist(rng_);
            targetData_[particleIdx].posY = jitterDist(rng_);
            targetData_[particleIdx].posZ = depth > 0 ? depthDist(rng_) * depth : 0.0f;
            targetData_[particleIdx].spinY = 0.0f;
            targetData_[particleIdx].r = cr * 0.3f;
            targetData_[particleIdx].g = cg * 0.3f;
            targetData_[particleIdx].b = cb * 0.3f;
            particleIdx++;
        }

        uploadTargets();
        return "";
#else
        (void)text; (void)fontFamily; (void)fontSize;
        (void)cr; (void)cg; (void)cb; (void)depth; (void)filled;
        return "Text shape requires Skia Graphite";
#endif
    }

    void onImGui() {
#ifdef MGFX_HAS_IMGUI
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(220, 0), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Controls")) {
            // Shape selector (fallback when no WebView)
            if (!hasEditor_) {
                if (ImGui::CollapsingHeader("Shape", ImGuiTreeNodeFlags_DefaultOpen)) {
                    const char* shapes[] = {"Sphere", "Cube", "Helix", "Torus"};
                    if (ImGui::Combo("Shape", &currentShape_, shapes, 4)) {
                        generateShape(currentShape_);
                        uploadTargets();
                    }
                }
            }

            // Simulation
            if (ImGui::CollapsingHeader("Simulation", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::SliderFloat("Lerp Speed", &lerpSpeed_, 0.01f, 0.3f);
            }

            // Rendering
            if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::SliderFloat("Size", &particleSize_, 0.003f, 0.05f);
                ImGui::SliderFloat("Falloff", &alphaFalloff_, 0.5f, 5.0f);
            }

            // Bloom
            if (ImGui::CollapsingHeader("Bloom")) {
                bool changed = false;
                changed |= ImGui::SliderFloat("Threshold", &bloomConfig_.threshold, 0.0f, 2.0f);
                changed |= ImGui::SliderFloat("Intensity", &bloomConfig_.intensity, 0.0f, 5.0f);
                changed |= ImGui::SliderInt("Blur", &bloomConfig_.blurPasses, 1, 5);
                if (changed && bloom_) bloom_->setConfig(bloomConfig_);
            }

            // Custom sliders
            bool hasSliders = false;
            for (int i = 0; i < kMaxSliders; i++) {
                if (sliders_[i].active) { hasSliders = true; break; }
            }
            if (hasSliders && ImGui::CollapsingHeader("Shape Controls", ImGuiTreeNodeFlags_DefaultOpen)) {
                for (int i = 0; i < kMaxSliders; i++) {
                    if (!sliders_[i].active) continue;
                    if (ImGui::SliderFloat(sliders_[i].name.c_str(),
                                           &sliders_[i].value,
                                           sliders_[i].min, sliders_[i].max)) {
                        float* target = scaleForTarget(sliders_[i].target);
                        if (target) *target = sliders_[i].value;
                    }
                }
            }

            // Camera
            if (ImGui::CollapsingHeader("Camera")) {
                float dist = orbitControls_.distance();
                if (ImGui::SliderFloat("Distance", &dist, 2.0f, 15.0f)) {
                    orbitControls_.setDistance(dist);
                }
            }

            // Post-processing effects
            if (postProcess_ && ImGui::CollapsingHeader("Post FX")) {
                if (auto* fx = dynamic_cast<mgfx::CRTEffect*>(postProcess_->getEffect("crt"))) {
                    bool enabled = fx->isEnabled();
                    if (ImGui::Checkbox("CRT", &enabled)) fx->setEnabled(enabled);
                    if (enabled) {
                        if (ImGui::SliderFloat("Scanlines", &fx->scanlineIntensity, 0.0f, 1.0f))
                            fx->setFloat("scanlineIntensity", fx->scanlineIntensity);
                        if (ImGui::SliderFloat("Curvature", &fx->curvature, 0.0f, 0.1f))
                            fx->setFloat("curvature", fx->curvature);
                        if (ImGui::SliderFloat("Flicker", &fx->flickerIntensity, 0.0f, 0.1f))
                            fx->setFloat("flickerIntensity", fx->flickerIntensity);
                    }
                }
                ImGui::Separator();
                if (auto* fx = dynamic_cast<mgfx::VignetteEffect*>(postProcess_->getEffect("vignette"))) {
                    bool enabled = fx->isEnabled();
                    if (ImGui::Checkbox("Vignette", &enabled)) fx->setEnabled(enabled);
                    if (enabled) {
                        if (ImGui::SliderFloat("Vig Intensity", &fx->intensity, 0.0f, 1.0f))
                            fx->setFloat("intensity", fx->intensity);
                        if (ImGui::SliderFloat("Softness", &fx->softness, 0.0f, 1.0f))
                            fx->setFloat("softness", fx->softness);
                    }
                }
                ImGui::Separator();
                if (auto* fx = dynamic_cast<mgfx::FilmGrainEffect*>(postProcess_->getEffect("filmgrain"))) {
                    bool enabled = fx->isEnabled();
                    if (ImGui::Checkbox("Film Grain", &enabled)) fx->setEnabled(enabled);
                    if (enabled) {
                        if (ImGui::SliderFloat("Grain", &fx->intensity, 0.0f, 0.5f))
                            fx->setFloat("intensity", fx->intensity);
                    }
                }
                ImGui::Separator();
                if (auto* fx = dynamic_cast<mgfx::PixelateEffect*>(postProcess_->getEffect("pixelate"))) {
                    bool enabled = fx->isEnabled();
                    if (ImGui::Checkbox("Pixelate", &enabled)) fx->setEnabled(enabled);
                    if (enabled) {
                        if (ImGui::SliderFloat("Pixel Size", &fx->pixelSize, 1.0f, 32.0f))
                            fx->setFloat("pixelSize", fx->pixelSize);
                    }
                }
                ImGui::Separator();
                if (auto* fx = dynamic_cast<mgfx::ChromaticAberrationEffect*>(postProcess_->getEffect("chromatic"))) {
                    bool enabled = fx->isEnabled();
                    if (ImGui::Checkbox("Chromatic", &enabled)) fx->setEnabled(enabled);
                    if (enabled) {
                        if (ImGui::SliderFloat("Aberration", &fx->amount, 0.0f, 0.05f))
                            fx->setFloat("amount", fx->amount);
                    }
                }
                ImGui::Separator();
                if (auto* fx = dynamic_cast<mgfx::ColorGradeEffect*>(postProcess_->getEffect("colorgrade"))) {
                    bool enabled = fx->isEnabled();
                    if (ImGui::Checkbox("Color Grade", &enabled)) fx->setEnabled(enabled);
                    if (enabled) {
                        if (ImGui::SliderFloat("Saturation", &fx->saturation, 0.0f, 2.0f))
                            fx->setFloat("saturation", fx->saturation);
                        if (ImGui::SliderFloat("Contrast", &fx->contrast, 0.5f, 2.0f))
                            fx->setFloat("contrast", fx->contrast);
                        if (ImGui::SliderFloat("Brightness", &fx->brightness, -1.0f, 1.0f))
                            fx->setFloat("brightness", fx->brightness);
                    }
                }
            }
        }
        ImGui::End();
#endif
    }

    // Native hosts use the same simulation without the ImGui control panel.
    void selectShape(int shape, bool force = false) {
        shape = std::clamp(shape, 0, 3);
        if (shape == currentShape_ && !force) return;
        currentShape_ = shape;
        generateShape(shape);
        uploadTargets();
    }
    void setPostProcessingEnabled(bool enabled) { if (postProcess_) postProcess_->setEnabled(enabled); }
    void setBloom(float threshold, float intensity, int blur) {
        bloomConfig_.threshold = threshold;
        bloomConfig_.intensity = intensity;
        bloomConfig_.blurPasses = blur;
        if (bloom_) bloom_->setConfig(bloomConfig_);
    }
    void look(float x, float y) {
        orbitControls_.setYaw(orbitControls_.yaw() - x * 0.005f);
        orbitControls_.setPitch(orbitControls_.pitch() - y * 0.005f);
    }
    void zoom(float amount) { orbitControls_.setDistance(orbitControls_.distance() - amount * 0.3f); }
    void resetCamera() {
        orbitControls_.setDistance(5.f);
        orbitControls_.setYaw(0.f);
        orbitControls_.setPitch(0.3f);
    }

    void setHasEditor(bool has) { hasEditor_ = has; }

    void onEvent(const mgfx::Event& event) {
        orbitControls_.onEvent(event);
    }

    // Parameters accessible for external control (e.g., MCP)
    float lerpSpeed_ = 0.05f;
    float particleSize_ = 0.012f;
    float alphaFalloff_ = 2.0f;

    // Scale factors for animation (controllable via custom sliders)
    float velocityScale_ = 1.0f;
    float waveSpeedScale_ = 1.0f;
    float spinScale_ = 1.0f;
    float orbitScale_ = 1.0f;
    float customParam1_ = 0.0f;
    float customParam2_ = 0.0f;

    // Custom slider definitions
    static constexpr int kMaxSliders = 8;
    struct SliderDef {
        std::string name;
        std::string target; // "velocityScale", "waveSpeedScale", "spinScale", "orbitScale"
        float min = 0.0f;
        float max = 1.0f;
        float value = 0.5f;
        bool active = false;
    };
    SliderDef sliders_[kMaxSliders];

    void clearSliders() {
        for (int i = 0; i < kMaxSliders; i++) sliders_[i].active = false;
    }

    float* scaleForTarget(const std::string& target) {
        if (target == "velocityScale") return &velocityScale_;
        if (target == "waveSpeedScale") return &waveSpeedScale_;
        if (target == "spinScale") return &spinScale_;
        if (target == "orbitScale") return &orbitScale_;
        if (target == "customParam1") return &customParam1_;
        if (target == "customParam2") return &customParam2_;
        return nullptr;
    }

private:
    static constexpr int kDefaultParticles = 20000;
    static constexpr int kMaxParticles = 50000;

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::BloomEffect> bloom_;
    std::unique_ptr<mgfx::PostProcessPipeline> postProcess_;
    ParticleOrbitControls orbitControls_;
    std::mt19937 rng_;

    // Compute resources
    WGPUShaderModule computeShader_ = nullptr;
    WGPUComputePipeline computePipeline_ = nullptr;
    WGPUBuffer currentStateBuffer_ = nullptr;
    WGPUBuffer targetBuffer_ = nullptr;
    WGPUBuffer simParamsBuffer_ = nullptr;
    WGPUBindGroupLayout computeBindGroupLayout_ = nullptr;
    WGPUBindGroup computeBindGroup_ = nullptr;

    // Render resources
    WGPUShaderModule renderShader_ = nullptr;
    WGPURenderPipeline renderPipeline_ = nullptr;
    WGPUBuffer billboardVertexBuffer_ = nullptr;
    WGPUBuffer renderUniformBuffer_ = nullptr;
    WGPUBindGroupLayout renderBindGroupLayout_ = nullptr;
    WGPUBindGroup renderBindGroup_ = nullptr;

    // State
    float time_ = 0.0f;
    float deltaTime_ = 0.0f;
    float waveTime_ = 0.0f; // phase-continuous wave clock (accumulates at waveSpeedScale rate)
    float spinTime_ = 0.0f; // phase-continuous spin clock (accumulates at spinScale rate)
    float orbitTime_ = 0.0f; // phase-continuous orbit clock (accumulates at orbitScale rate)
    int particleCount_ = kDefaultParticles;
    int pendingParticleCount_ = kDefaultParticles;
    int currentShape_ = 0;
    bool hasEditor_ = false;
    int sampleCount_ = 1;
    int pendingSampleCount_ = 1;

    mgfx::BloomConfig bloomConfig_ = {
        .threshold = 0.2f,
        .intensity = 1.5f,
        .blurPasses = 4,
        .enableToneMapping = true,
        .enableGammaCorrection = true,
        .blurWeights = {0.5f, 0.3f, 0.2f, 0.1f, 0.05f}
    };

    // Per-particle layout: pos(3f) + seed(1f) + color(3f) + pad(1f) = 32 bytes
    struct ParticleState {
        float posX, posY, posZ;
        float seed;
        float r, g, b;
        float pad;
    };

    // Target layout: pos(3f) + orbitSpeed(1f) + color(3f) + spinY(1f) + velocity(3f) + orbitRadius(1f) + spin XZ(2f) + pad(2f) = 64 bytes
    struct ParticleTarget {
        float posX, posY, posZ;
        float orbitSpeed;  // angular velocity (rad/s) for orbiting around target pos
        float r, g, b;
        float spinY;       // rigid Y-axis spin speed (rad/s)
        float vx, vy, vz;  // velocity oscillation amplitude
        float orbitRadius;  // orbit radius (0 = no orbit)
        float spinX, spinZ; // rigid X/Z-axis spin speeds (rad/s)
        float wavePhase;    // phase offset for velocity oscillation (overrides random seed)
        float waveSpeed;    // oscillation speed (default 2.0)
    };

    struct SimParams {
        float time;
        float lerpSpeed;
        float velocityScale;
        float waveTime; // phase-continuous wave clock
        uint32_t numParticles;
        float deltaTime;
        float spinTime; // phase-continuous spin clock
        float orbitTime; // phase-continuous orbit clock
        float spinDelta; // spinTime increment this frame (for un-rotating previous frame)
        float customParam1;
        float customParam2;
        float pad0; // pad to 48 bytes (multiple of 16)
    };

    struct RenderUniforms {
        float viewProj[16];
        float cameraPosX, cameraPosY, cameraPosZ;
        float time;
        float particleSize;
        float alphaFalloff;
        float pad0;
        float pad1;
    };

    std::vector<ParticleTarget> targetData_;
    std::vector<ParticleState> initialData_;

    // -----------------------------------------------------------------------
    // Shape generation
    // -----------------------------------------------------------------------

    void generateSphere(float radius = 1.5f) {
        const float goldenAngle = static_cast<float>(M_PI) * (3.0f - std::sqrt(5.0f));
        for (int i = 0; i < particleCount_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(particleCount_ - 1);
            float y = 1.0f - 2.0f * t;
            float r = std::sqrt(1.0f - y * y);
            float theta = goldenAngle * static_cast<float>(i);

            targetData_[i].posX = std::cos(theta) * r * radius;
            targetData_[i].posY = y * radius;
            targetData_[i].posZ = std::sin(theta) * r * radius;

            // Cyan gradient
            targetData_[i].r = 0.1f + 0.2f * t;
            targetData_[i].g = 0.6f + 0.4f * t;
            targetData_[i].b = 1.0f;

        }
    }

    void generateCube(float size = 2.5f) {
        int perSide = static_cast<int>(std::ceil(std::cbrt(static_cast<double>(particleCount_))));
        int idx = 0;
        for (int x = 0; x < perSide && idx < particleCount_; x++) {
            for (int y = 0; y < perSide && idx < particleCount_; y++) {
                for (int z = 0; z < perSide && idx < particleCount_; z++, idx++) {
                    float fx = (perSide > 1) ? static_cast<float>(x) / static_cast<float>(perSide - 1) : 0.5f;
                    float fy = (perSide > 1) ? static_cast<float>(y) / static_cast<float>(perSide - 1) : 0.5f;
                    float fz = (perSide > 1) ? static_cast<float>(z) / static_cast<float>(perSide - 1) : 0.5f;
                    targetData_[idx].posX = (fx - 0.5f) * size;
                    targetData_[idx].posY = (fy - 0.5f) * size;
                    targetData_[idx].posZ = (fz - 0.5f) * size;

                    // Warm orange
                    targetData_[idx].r = 1.0f;
                    targetData_[idx].g = 0.4f + 0.3f * fy;
                    targetData_[idx].b = 0.1f;

                }
            }
        }
    }

    void generateHelix(float radius = 1.0f, float height = 3.0f) {
        int half = particleCount_ / 2;
        for (int i = 0; i < particleCount_; i++) {
            int strand = (i < half) ? 0 : 1;
            int j = (strand == 0) ? i : (i - half);
            int count = (strand == 0) ? half : (particleCount_ - half);
            float t = (count > 1) ? static_cast<float>(j) / static_cast<float>(count - 1) : 0.5f;
            float angle = t * 4.0f * static_cast<float>(M_PI) + strand * static_cast<float>(M_PI);

            targetData_[i].posX = std::cos(angle) * radius;
            targetData_[i].posY = (t - 0.5f) * height;
            targetData_[i].posZ = std::sin(angle) * radius;


            if (strand == 0) {
                targetData_[i].r = 0.2f;
                targetData_[i].g = 1.0f;
                targetData_[i].b = 0.4f;
            } else {
                targetData_[i].r = 0.8f;
                targetData_[i].g = 0.2f;
                targetData_[i].b = 1.0f;
            }

        }
    }

    void generateTorus(float R = 1.2f, float r = 0.5f) {
        int n = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(particleCount_) * R / r)));
        int m = static_cast<int>(std::ceil(static_cast<double>(particleCount_) / n));
        int idx = 0;
        for (int i = 0; i < n && idx < particleCount_; i++) {
            for (int j = 0; j < m && idx < particleCount_; j++, idx++) {
                float u = 2.0f * static_cast<float>(M_PI) * static_cast<float>(i) / static_cast<float>(n);
                float v = 2.0f * static_cast<float>(M_PI) * static_cast<float>(j) / static_cast<float>(m);

                targetData_[idx].posX = (R + r * std::cos(v)) * std::cos(u);
                targetData_[idx].posY = r * std::sin(v);
                targetData_[idx].posZ = (R + r * std::cos(v)) * std::sin(u);
                targetData_[idx].spinY = 0.0f;

                float t = static_cast<float>(j) / static_cast<float>(m);
                targetData_[idx].r = 1.0f;
                targetData_[idx].g = 0.2f + 0.6f * t;
                targetData_[idx].b = 0.2f;
            }
        }
    }

    void generateShape(int shapeIndex) {
        switch (shapeIndex) {
            case 0: generateSphere(); break;
            case 1: generateCube(); break;
            case 2: generateHelix(); break;
            case 3: generateTorus(); break;
            default: generateSphere(); break;
        }
    }

    void uploadTargets() {
        wgpuQueueWriteBuffer(ctx_.queue(), targetBuffer_, 0,
                             targetData_.data(),
                             static_cast<size_t>(particleCount_) * sizeof(ParticleTarget));
    }

    void initializeParticles() {
        std::uniform_real_distribution<float> seedDist(0.0f, 1.0f);

        // Generate initial sphere targets
        generateShape(currentShape_);

        // Initialize current state = target positions + random seeds
        for (int i = 0; i < particleCount_; i++) {
            initialData_[i].posX = targetData_[i].posX;
            initialData_[i].posY = targetData_[i].posY;
            initialData_[i].posZ = targetData_[i].posZ;
            initialData_[i].seed = seedDist(rng_);
            initialData_[i].r = targetData_[i].r;
            initialData_[i].g = targetData_[i].g;
            initialData_[i].b = targetData_[i].b;
            initialData_[i].pad = 0.0f;
        }

        wgpuQueueWriteBuffer(ctx_.queue(), currentStateBuffer_, 0,
                             initialData_.data(),
                             static_cast<size_t>(particleCount_) * sizeof(ParticleState));
        uploadTargets();
    }

    // -----------------------------------------------------------------------
    // Compute pipeline
    // -----------------------------------------------------------------------

    void createComputePipeline() {
        WGPUDevice device = ctx_.device();

        const char* computeCode = R"(
struct Particle {
    pos: vec3f,
    seed: f32,
    color: vec3f,
    _pad: f32,
}

struct Target {
    pos: vec3f,
    orbitSpeed: f32,
    color: vec3f,
    spinY: f32,
    velocity: vec3f,
    orbitRadius: f32,
    spinX: f32,
    spinZ: f32,
    wavePhase: f32,
    waveSpeed: f32,
}

struct SimParams {
    time: f32,
    lerpSpeed: f32,
    velocityScale: f32,
    waveTime: f32,
    numParticles: u32,
    deltaTime: f32,
    spinTime: f32,
    orbitTime: f32,
    spinDelta: f32,
    customParam1: f32,
    customParam2: f32,
    _pad0: f32,
}

@group(0) @binding(0) var<uniform> params: SimParams;
@group(0) @binding(1) var<storage, read> targets: array<Target>;
@group(0) @binding(2) var<storage, read_write> particles: array<Particle>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let idx = id.x;
    if (idx >= params.numParticles) { return; }

    var p = particles[idx];
    let t = targets[idx];

    // --- Un-rotate particle position from previous frame's spin angle (into body space) ---
    let prevSpinTime = params.spinTime - params.spinDelta;
    if (abs(t.spinZ) > 0.001) {
        let a = -prevSpinTime * t.spinZ;
        let c = cos(a); let s = sin(a);
        p.pos = vec3f(p.pos.x * c - p.pos.y * s, p.pos.x * s + p.pos.y * c, p.pos.z);
    }
    if (abs(t.spinY) > 0.001) {
        let a = -prevSpinTime * t.spinY;
        let c = cos(a); let s = sin(a);
        p.pos = vec3f(p.pos.x * c + p.pos.z * s, p.pos.y, -p.pos.x * s + p.pos.z * c);
    }
    if (abs(t.spinX) > 0.001) {
        let a = -prevSpinTime * t.spinX;
        let c = cos(a); let s = sin(a);
        p.pos = vec3f(p.pos.x, p.pos.y * c - p.pos.z * s, p.pos.y * s + p.pos.z * c);
    }

    // --- Body-space: compute effective target (orbit only, no spin) ---
    var effectiveTarget = t.pos;

    // Apply orbit (using phase-continuous orbitTime)
    if (t.orbitRadius > 0.001) {
        let angle = params.orbitTime * t.orbitSpeed + p.seed * 6.28318;
        let tilt = p.seed * 3.14159;
        let cosA = cos(angle);
        let sinA = sin(angle);
        let cosT = cos(tilt);
        let sinT = sin(tilt);
        let orbitOffset = vec3f(
            cosA * t.orbitRadius,
            sinA * t.orbitRadius * sinT,
            sinA * t.orbitRadius * cosT
        );
        effectiveTarget = t.pos + orbitOffset;
    }

    // Undo previous frame's wave displacement before lerping
    let vs = params.velocityScale;
    let velScaled = t.velocity * vs;
    let velLen = length(velScaled);
    if (velLen > 0.001) {
        p.pos = p.pos - velScaled * p._pad;
    }

    // Lerp in body space toward target
    p.pos = mix(p.pos, effectiveTarget, params.lerpSpeed);

    // Apply new wave displacement and store sin value for next frame
    if (velLen > 0.001) {
        let phase = select(p.seed * 6.28318, t.wavePhase, abs(t.wavePhase) > 0.0001 || abs(t.waveSpeed) > 0.0001);
        let baseSpeed = select(2.0, t.waveSpeed, abs(t.waveSpeed) > 0.0001);
        // Use waveTime (phase-continuous clock) instead of time * scale
        let sinVal = sin(params.waveTime * baseSpeed + phase);
        p.pos = p.pos + velScaled * sinVal;
        p._pad = sinVal;
    } else {
        p._pad = 0.0;
    }

    // --- Re-rotate from body space to world space with current spin angle ---
    if (abs(t.spinX) > 0.001) {
        let a = params.spinTime * t.spinX;
        let c = cos(a); let s = sin(a);
        p.pos = vec3f(p.pos.x, p.pos.y * c - p.pos.z * s, p.pos.y * s + p.pos.z * c);
    }
    if (abs(t.spinY) > 0.001) {
        let a = params.spinTime * t.spinY;
        let c = cos(a); let s = sin(a);
        p.pos = vec3f(p.pos.x * c + p.pos.z * s, p.pos.y, -p.pos.x * s + p.pos.z * c);
    }
    if (abs(t.spinZ) > 0.001) {
        let a = params.spinTime * t.spinZ;
        let c = cos(a); let s = sin(a);
        p.pos = vec3f(p.pos.x * c - p.pos.y * s, p.pos.x * s + p.pos.y * c, p.pos.z);
    }

    // Lerp color toward target color (or spiral-computed color if customParam1 > 0)
    var targetColor = t.color;
    if (params.customParam1 > 0.0) {
        // Compute spiral band color from target position
        let lon = atan2(t.pos.z, t.pos.x);
        let latT = (t.pos.y / 1.5 + 1.0) * 0.5; // 0 at bottom, 1 at top
        let wraps = params.customParam1;
        let band = fract(lon / (2.0 * 3.14159265) + (1.0 - latT) * wraps);
        // French tricolor with smooth transitions
        let blue = vec3f(0.0, 0.15, 0.6);
        let white = vec3f(1.0, 1.0, 1.0);
        let red = vec3f(0.9, 0.1, 0.15);
        let edge = 0.04; // transition width
        let bw = smoothstep(0.333 - edge, 0.333 + edge, band);
        let wr = smoothstep(0.666 - edge, 0.666 + edge, band);
        targetColor = mix(mix(blue, white, bw), red, wr);
    }
    p.color = mix(p.color, targetColor, params.lerpSpeed);

    particles[idx] = p;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(computeCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Particle Shapes Compute");
        computeShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout: uniform + read storage + read_write storage
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Compute;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = sizeof(SimParams);

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Compute;
        entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Compute;
        entries[2].buffer.type = WGPUBufferBindingType_Storage;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        computeBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &computeBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.compute.module = computeShader_;
        pipelineDesc.compute.entryPoint = toStringView("main");
        computePipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);

        createComputeBindGroup();
    }

    void createComputeBindGroup() {
        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].buffer = simParamsBuffer_;
        bgEntries[0].size = sizeof(SimParams);

        bgEntries[1].binding = 1;
        bgEntries[1].buffer = targetBuffer_;
        bgEntries[1].size = static_cast<uint64_t>(kMaxParticles) * sizeof(ParticleTarget);

        bgEntries[2].binding = 2;
        bgEntries[2].buffer = currentStateBuffer_;
        bgEntries[2].size = static_cast<uint64_t>(kMaxParticles) * sizeof(ParticleState);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = computeBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        computeBindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }

    void releaseComputeBindGroup() {
        if (computeBindGroup_) { wgpuBindGroupRelease(computeBindGroup_); computeBindGroup_ = nullptr; }
    }

    void releaseComputePipeline() {
        releaseComputeBindGroup();
        if (computeBindGroupLayout_) { wgpuBindGroupLayoutRelease(computeBindGroupLayout_); computeBindGroupLayout_ = nullptr; }
        if (computePipeline_) { wgpuComputePipelineRelease(computePipeline_); computePipeline_ = nullptr; }
        if (computeShader_) { wgpuShaderModuleRelease(computeShader_); computeShader_ = nullptr; }
    }

    void updateSimParams() {
        SimParams params = {};
        params.time = time_;
        params.lerpSpeed = lerpSpeed_;
        params.velocityScale = velocityScale_;
        params.waveTime = waveTime_;
        params.numParticles = static_cast<uint32_t>(particleCount_);
        params.deltaTime = deltaTime_;
        params.spinTime = spinTime_;
        params.orbitTime = orbitTime_;
        params.spinDelta = deltaTime_ * spinScale_;
        params.customParam1 = customParam1_;
        params.customParam2 = customParam2_;
        wgpuQueueWriteBuffer(ctx_.queue(), simParamsBuffer_, 0, &params, sizeof(SimParams));
    }

    void runComputePass() {
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);

        wgpuComputePassEncoderSetPipeline(pass, computePipeline_);
        wgpuComputePassEncoderSetBindGroup(pass, 0, computeBindGroup_, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass,
            static_cast<uint32_t>((particleCount_ + 63) / 64), 1, 1);

        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    // -----------------------------------------------------------------------
    // Render pipeline
    // -----------------------------------------------------------------------

    void createRenderPipeline() {
        WGPUDevice device = ctx_.device();

        const char* renderCode = R"(
struct RenderUniforms {
    viewProj: mat4x4f,
    cameraPos: vec3f,
    time: f32,
    particleSize: f32,
    alphaFalloff: f32,
    _pad0: f32,
    _pad1: f32,
}

@group(0) @binding(0) var<uniform> uniforms: RenderUniforms;

struct VertexInput {
    @location(0) offset: vec2f,
    @location(1) position: vec3f,
    @location(2) seed: f32,
    @location(3) color: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;

    var worldPos = in.position;

    // Billboard orientation (face camera)
    let toCamera = normalize(uniforms.cameraPos - worldPos);
    var right = normalize(cross(vec3f(0.0, 1.0, 0.0), toCamera));
    var up = normalize(cross(toCamera, right));

    if (length(right) < 0.001) {
        right = vec3f(1.0, 0.0, 0.0);
        up = vec3f(0.0, 0.0, 1.0);
    }

    let billboardPos = worldPos + (right * in.offset.x + up * in.offset.y) * uniforms.particleSize;
    out.position = uniforms.viewProj * vec4f(billboardPos, 1.0);
    out.uv = in.offset + 0.5;
    out.color = in.color;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let dist = length(in.uv - 0.5) * 2.0;
    if (dist > 1.0) { discard; }

    let alpha = exp(-uniforms.alphaFalloff * dist * dist);
    let emissive = in.color * 1.5;
    return vec4f(emissive, alpha);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(renderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Particle Shapes Render");
        renderShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex layout: billboard quad offset
        WGPUVertexAttribute vertexAttr = {};
        vertexAttr.format = WGPUVertexFormat_Float32x2;
        vertexAttr.offset = 0;
        vertexAttr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 8;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &vertexAttr;

        // Instance layout: position(3f) + seed(1f) + color(3f) + pad(1f) = 32 bytes
        WGPUVertexAttribute instanceAttrs[3] = {};
        instanceAttrs[0].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[0].offset = 0;
        instanceAttrs[0].shaderLocation = 1; // position
        instanceAttrs[1].format = WGPUVertexFormat_Float32;
        instanceAttrs[1].offset = 12;
        instanceAttrs[1].shaderLocation = 2; // seed
        instanceAttrs[2].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[2].offset = 16;
        instanceAttrs[2].shaderLocation = 3; // color

        WGPUVertexBufferLayout instanceLayout = {};
        instanceLayout.arrayStride = 32;
        instanceLayout.stepMode = WGPUVertexStepMode_Instance;
        instanceLayout.attributeCount = 3;
        instanceLayout.attributes = instanceAttrs;

        WGPUVertexBufferLayout layouts[2] = {vertexLayout, instanceLayout};

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        renderBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &renderBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Additive blending
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_One;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_One;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = mgfx::BloomEffect::kHDRFormat;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = renderShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        // Depth state - no depth write for additive particles
        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = renderShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = layouts;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;

        renderPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Render bind group
        recreateRenderBindGroup();
    }

    void recreateRenderBindGroup() {
        if (renderBindGroup_) { wgpuBindGroupRelease(renderBindGroup_); renderBindGroup_ = nullptr; }

        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = renderUniformBuffer_;
        bindEntry.size = sizeof(RenderUniforms);

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = renderBindGroupLayout_;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindEntry;
        renderBindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bindGroupDesc);
    }

    void releaseRenderPipeline() {
        if (renderBindGroup_) { wgpuBindGroupRelease(renderBindGroup_); renderBindGroup_ = nullptr; }
        if (renderBindGroupLayout_) { wgpuBindGroupLayoutRelease(renderBindGroupLayout_); renderBindGroupLayout_ = nullptr; }
        if (renderPipeline_) { wgpuRenderPipelineRelease(renderPipeline_); renderPipeline_ = nullptr; }
        if (renderShader_) { wgpuShaderModuleRelease(renderShader_); renderShader_ = nullptr; }
    }

    void updateRenderUniforms() {
        RenderUniforms uniforms = {};

        glm::vec3 camPos = orbitControls_.getPosition();
        uniforms.cameraPosX = camPos.x;
        uniforms.cameraPosY = camPos.y;
        uniforms.cameraPosZ = camPos.z;

        float aspect = static_cast<float>(window_->pixelWidth()) / static_cast<float>(window_->pixelHeight());
        glm::mat4 viewProj = orbitControls_.getViewProjectionMatrix(aspect, 45.0f, 0.1f, 100.0f);
        std::memcpy(uniforms.viewProj, glm::value_ptr(viewProj), 64);

        uniforms.time = time_;
        uniforms.particleSize = particleSize_;
        uniforms.alphaFalloff = alphaFalloff_;
        uniforms.pad0 = 0.0f;
        uniforms.pad1 = 0.0f;

        // Sync slider values to scale factors
        for (int i = 0; i < kMaxSliders; i++) {
            if (!sliders_[i].active) continue;
            float* target = scaleForTarget(sliders_[i].target);
            if (target) *target = sliders_[i].value;
        }

        wgpuQueueWriteBuffer(ctx_.queue(), renderUniformBuffer_, 0, &uniforms, sizeof(RenderUniforms));
    }

    void renderParticles(WGPURenderPassEncoder pass, int /*width*/, int /*height*/) {
        wgpuRenderPassEncoderSetPipeline(pass, renderPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, renderBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, billboardVertexBuffer_, 0, 6 * 2 * sizeof(float));
        wgpuRenderPassEncoderSetVertexBuffer(pass, 1, currentStateBuffer_, 0,
                                             static_cast<uint64_t>(particleCount_) * sizeof(ParticleState));
        wgpuRenderPassEncoderDraw(pass, 6, static_cast<uint32_t>(particleCount_), 0, 0);
    }

    // -----------------------------------------------------------------------
    // Buffer management
    // -----------------------------------------------------------------------

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Billboard quad vertices
        float vertices[] = {
            -0.5f, -0.5f,
             0.5f, -0.5f,
             0.5f,  0.5f,
            -0.5f, -0.5f,
             0.5f,  0.5f,
            -0.5f,  0.5f,
        };

        WGPUBufferDescriptor vertexDesc = {};
        vertexDesc.size = sizeof(vertices);
        vertexDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        billboardVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vertexDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), billboardVertexBuffer_, 0, vertices, sizeof(vertices));

        // Current state buffer (storage + vertex for instancing)
        WGPUBufferDescriptor stateDesc = {};
        stateDesc.size = static_cast<uint64_t>(kMaxParticles) * sizeof(ParticleState);
        stateDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        currentStateBuffer_ = wgpuDeviceCreateBuffer(device, &stateDesc);

        // Target buffer (storage only, written by CPU)
        WGPUBufferDescriptor targetDesc = {};
        targetDesc.size = static_cast<uint64_t>(kMaxParticles) * sizeof(ParticleTarget);
        targetDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        targetBuffer_ = wgpuDeviceCreateBuffer(device, &targetDesc);

        // Sim params uniform
        WGPUBufferDescriptor simDesc = {};
        simDesc.size = sizeof(SimParams);
        simDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        simParamsBuffer_ = wgpuDeviceCreateBuffer(device, &simDesc);

        // Render uniform
        WGPUBufferDescriptor renderDesc = {};
        renderDesc.size = sizeof(RenderUniforms);
        renderDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        renderUniformBuffer_ = wgpuDeviceCreateBuffer(device, &renderDesc);
    }

    // Render bloom output to an offscreen texture (for postprocess pipeline)
    void renderToTexture(WGPUTexture target, WGPUTextureFormat format) {
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = format;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        WGPUTextureView targetView = wgpuTextureCreateView(target, &viewDesc);

        WGPUCommandEncoderDescriptor encDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), &encDesc);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = targetView;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

        bloom_->render(
            [this](WGPURenderPassEncoder p, int w, int h) {
                renderParticles(p, w, h);
            },
            pass,
            format
        );

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
        wgpuCommandEncoderRelease(encoder);
        wgpuTextureViewRelease(targetView);
    }

    void releaseBuffers() {
        if (renderUniformBuffer_) { wgpuBufferRelease(renderUniformBuffer_); renderUniformBuffer_ = nullptr; }
        if (simParamsBuffer_) { wgpuBufferRelease(simParamsBuffer_); simParamsBuffer_ = nullptr; }
        if (targetBuffer_) { wgpuBufferRelease(targetBuffer_); targetBuffer_ = nullptr; }
        if (currentStateBuffer_) { wgpuBufferRelease(currentStateBuffer_); currentStateBuffer_ = nullptr; }
        if (billboardVertexBuffer_) { wgpuBufferRelease(billboardVertexBuffer_); billboardVertexBuffer_ = nullptr; }
    }
};
