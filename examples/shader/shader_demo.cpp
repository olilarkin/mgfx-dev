#include "shader_demo.h"

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkShader.h"
#include "include/core/SkColorFilter.h"

// SDL for key codes
#include <SDL3/SDL_keycode.h>

// File system
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fs = std::filesystem;

namespace {

void drawText(SkCanvas* canvas, const char* text, float x, float y, float size, SkColor color) {
    SkPaint paint;
    paint.setColor(color);
    paint.setAntiAlias(true);

    SkFont font(SkTypeface::MakeEmpty(), size);
    canvas->drawString(text, x, y, font, paint);
}

std::string getBaseName(const std::string& path) {
    fs::path p(path);
    return p.stem().string();
}

} // anonymous namespace

ShaderDemo::ShaderDemo(mgfx::Context& ctx, const std::string& shaderDir)
    : ctx_(ctx), shaderDir_(shaderDir) {

    loadShaders();

    // Load grayscale filter
    std::string filterPath = shaderDir_ + "/grayscale_filter.sksl";
    auto filterResult = mgfx::RuntimeShader::MakeColorFilterFromFile(filterPath);
    if (filterResult.ok()) {
        grayscaleFilter_ = std::move(*filterResult);
    }

    // Load first shader
    if (!shaderFiles_.empty()) {
        loadShader(0);
    }

    // Set up the Skia render callback
#ifdef MGFX_HAS_GRAPHITE
    ctx_.setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    // Set up event callback
    ctx_.setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

ShaderDemo::~ShaderDemo() = default;

void ShaderDemo::loadShaders() {
    shaderFiles_.clear();

    // Scan shader directory for .sksl files
    try {
        for (const auto& entry : fs::directory_iterator(shaderDir_)) {
            if (entry.is_regular_file() && entry.path().extension() == ".sksl") {
                std::string filename = entry.path().filename().string();
                // Skip filter and blender files (they have different signatures)
                if (filename.find("filter") != std::string::npos ||
                    filename.find("blender") != std::string::npos) {
                    continue;
                }

                ShaderInfo info;
                info.name = getBaseName(entry.path().string());
                info.path = entry.path().string();
                shaderFiles_.push_back(info);
            }
        }
    } catch (const std::exception& e) {
        printf("Error scanning shader directory: %s\n", e.what());
    }

    // Sort by name
    std::sort(shaderFiles_.begin(), shaderFiles_.end(),
              [](const ShaderInfo& a, const ShaderInfo& b) {
                  return a.name < b.name;
              });

    printf("Found %zu shaders in %s\n", shaderFiles_.size(), shaderDir_.c_str());
    for (const auto& info : shaderFiles_) {
        printf("  - %s\n", info.name.c_str());
    }
}

void ShaderDemo::loadShader(int index) {
    if (index < 0 || index >= static_cast<int>(shaderFiles_.size())) {
        return;
    }

    currentShaderIndex_ = index;
    const auto& info = shaderFiles_[index];

    auto result = mgfx::RuntimeShader::MakeShaderFromFile(info.path);
    if (result.ok()) {
        currentShader_ = std::move(*result);
        currentShaderName_ = info.name;
        shaderError_.clear();
        printf("Loaded shader: %s\n", info.name.c_str());

        // Print uniforms
        printf("  Uniforms:\n");
        for (const auto& u : currentShader_.uniforms()) {
            printf("    %s (type=%d, offset=%zu)\n",
                   u.name.c_str(), static_cast<int>(u.type), u.offset);
        }
    } else {
        shaderError_ = info.name + ": " + result.error;
        printf("Failed to load %s: %s\n", info.name.c_str(), result.error.c_str());
    }
}

void ShaderDemo::nextShader() {
    if (shaderFiles_.empty()) return;
    int next = (currentShaderIndex_ + 1) % static_cast<int>(shaderFiles_.size());
    loadShader(next);
}

void ShaderDemo::prevShader() {
    if (shaderFiles_.empty()) return;
    int prev = currentShaderIndex_ - 1;
    if (prev < 0) prev = static_cast<int>(shaderFiles_.size()) - 1;
    loadShader(prev);
}

void ShaderDemo::onRender(SkCanvas* canvas) {
    // Use pixel dimensions for shader coordinates (accounts for HiDPI)
    auto* window = ctx_.primaryWindow();
    float width = static_cast<float>(window ? window->pixelWidth() : ctx_.width());
    float height = static_cast<float>(window ? window->pixelHeight() : ctx_.height());

    // Clear background
    canvas->clear(SkColorSetRGB(20, 20, 25));

    // Update time
    time_ += 0.016f;

    if (!shaderError_.empty()) {
        // Draw error message
        drawText(canvas, "Shader Error:", 20, 50, 24, SK_ColorRED);
        drawText(canvas, shaderError_.c_str(), 20, 80, 16, SK_ColorWHITE);
    } else if (currentShader_.isValid()) {
        // Set up uniforms - try common uniform names
        mgfx::UniformData uniforms;

        // Resolution (try different naming conventions)
        if (currentShader_.findUniform("iResolution")) {
            // Check if it's float2 or float3
            auto* u = currentShader_.findUniform("iResolution");
            if (u->type == mgfx::UniformType::Float2) {
                uniforms.set("iResolution", width, height);
            } else {
                uniforms.set("iResolution", width, height, 1.0f);
            }
        }

        // Time
        if (currentShader_.findUniform("iTime")) {
            uniforms.set("iTime", time_);
        }

        // Mouse (default to center)
        if (currentShader_.findUniform("iMouse")) {
            uniforms.set("iMouse", width / 2.0f, height / 2.0f, 0.0f, 0.0f);
        }

        // Create and draw shader
        auto shader = currentShader_.makeShader(uniforms);
        if (shader) {
            SkPaint paint;
            paint.setShader(shader);

            // Apply grayscale filter if enabled
            if (applyFilter_ && grayscaleFilter_.isValid()) {
                filterStrength_ = 0.5f + 0.5f * std::sin(time_ * 2.0f);
                mgfx::UniformData filterUniforms;
                filterUniforms.set("strength", filterStrength_);
                auto filter = grayscaleFilter_.makeColorFilter(filterUniforms);
                if (filter) {
                    paint.setColorFilter(filter);
                }
            }

            canvas->drawRect(SkRect::MakeWH(width, height), paint);
        }
    }

    // Draw UI overlay
    char info[256];
    snprintf(info, sizeof(info), "Shader %d/%d: %s",
             currentShaderIndex_ + 1,
             static_cast<int>(shaderFiles_.size()),
             currentShaderName_.c_str());
    drawText(canvas, info, 20, 30, 20, SK_ColorWHITE);

    if (applyFilter_) {
        char filterInfo[64];
        snprintf(filterInfo, sizeof(filterInfo), "Filter: %.0f%%", filterStrength_ * 100);
        drawText(canvas, filterInfo, 20, 55, 16, SK_ColorYELLOW);
    }

    // Instructions
    drawText(canvas, "LEFT/RIGHT: Change shader | F: Toggle filter | ESC: Quit",
             20, height - 20, 14, SK_ColorGRAY);
}

void ShaderDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;

        case mgfx::Event::Type::KeyDown:
            if (event.key.keycode == SDLK_ESCAPE) {
                shouldClose_ = true;
            } else if (event.key.keycode == SDLK_LEFT) {
                prevShader();
            } else if (event.key.keycode == SDLK_RIGHT) {
                nextShader();
            } else if (event.key.keycode == SDLK_F) {
                applyFilter_ = !applyFilter_;
            }
            break;

        default:
            break;
    }
}
