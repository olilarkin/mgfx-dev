#include "lygia_demo.h"

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkShader.h"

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

LygiaDemo::LygiaDemo(mgfx::Context& ctx, const std::string& shaderDir,
                     const std::string& initialShader)
    : window_(ctx.windows()[0]), shaderDir_(shaderDir) {

    loadShaders();

    // Find initial shader by name, or default to first
    int initialIndex = 0;
    if (!initialShader.empty()) {
        for (size_t i = 0; i < shaderFiles_.size(); i++) {
            if (shaderFiles_[i].name == initialShader) {
                initialIndex = static_cast<int>(i);
                break;
            }
        }
        if (initialIndex == 0 && !shaderFiles_.empty() &&
            shaderFiles_[0].name != initialShader) {
            printf("Warning: shader '%s' not found, using '%s'\n",
                   initialShader.c_str(), shaderFiles_[0].name.c_str());
        }
    }

    // Load initial shader
    if (!shaderFiles_.empty()) {
        loadShader(initialIndex);
    }

    // Set up the Skia render callback
#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

LygiaDemo::~LygiaDemo() = default;

std::string LygiaDemo::categorizeShader(const std::string& name) const {
    if (name.find("sdf") != std::string::npos) {
        return "SDF";
    } else if (name.find("simplex") != std::string::npos ||
               name.find("fbm") != std::string::npos ||
               name.find("voronoi") != std::string::npos ||
               name.find("worley") != std::string::npos ||
               name.find("noise") != std::string::npos) {
        return "Generative";
    } else if (name.find("palette") != std::string::npos ||
               name.find("hue") != std::string::npos ||
               name.find("color") != std::string::npos) {
        return "Color";
    }
    return "Combined";
}

void LygiaDemo::loadShaders() {
    shaderFiles_.clear();

    // Scan shader directory for .sksl files
    try {
        for (const auto& entry : fs::directory_iterator(shaderDir_)) {
            if (entry.is_regular_file() && entry.path().extension() == ".sksl") {
                ShaderInfo info;
                info.name = getBaseName(entry.path().string());
                info.path = entry.path().string();
                info.category = categorizeShader(info.name);
                shaderFiles_.push_back(info);
            }
        }
    } catch (const std::exception& e) {
        printf("Error scanning shader directory: %s\n", e.what());
    }

    // Sort by category then name
    std::sort(shaderFiles_.begin(), shaderFiles_.end(),
              [](const ShaderInfo& a, const ShaderInfo& b) {
                  if (a.category != b.category) {
                      return a.category < b.category;
                  }
                  return a.name < b.name;
              });

    printf("Found %zu Lygia shaders in %s\n", shaderFiles_.size(), shaderDir_.c_str());
    for (const auto& info : shaderFiles_) {
        printf("  [%s] %s\n", info.category.c_str(), info.name.c_str());
    }
}

void LygiaDemo::loadShader(int index) {
    if (index < 0 || index >= static_cast<int>(shaderFiles_.size())) {
        return;
    }

    currentShaderIndex_ = index;
    const auto& info = shaderFiles_[index];

    auto result = mgfx::RuntimeShader::MakeShaderFromFile(info.path);
    if (result.ok()) {
        currentShader_ = std::move(*result);
        currentShaderName_ = info.name;
        currentCategory_ = info.category;
        shaderError_.clear();
        printf("Loaded shader: [%s] %s\n", info.category.c_str(), info.name.c_str());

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

void LygiaDemo::nextShader() {
    if (shaderFiles_.empty()) return;
    int next = (currentShaderIndex_ + 1) % static_cast<int>(shaderFiles_.size());
    loadShader(next);
}

void LygiaDemo::prevShader() {
    if (shaderFiles_.empty()) return;
    int prev = currentShaderIndex_ - 1;
    if (prev < 0) prev = static_cast<int>(shaderFiles_.size()) - 1;
    loadShader(prev);
}

void LygiaDemo::onRender(SkCanvas* canvas) {
    // Use pixel dimensions for shader coordinates (accounts for HiDPI)
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Clear background
    canvas->clear(SkColorSetRGB(10, 10, 15));

    // Update time
    time_ += 0.016f;

    if (!shaderError_.empty()) {
        // Draw error message
        drawText(canvas, "Shader Error:", 20, 50, 24, SK_ColorRED);
        drawText(canvas, shaderError_.c_str(), 20, 80, 16, SK_ColorWHITE);
    } else if (currentShader_.isValid()) {
        // Set up uniforms
        mgfx::UniformData uniforms;

        // Resolution (try different naming conventions)
        if (currentShader_.findUniform("iResolution")) {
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

        // Mouse
        if (currentShader_.findUniform("iMouse")) {
            uniforms.set("iMouse", mouseX_, mouseY_, mouseClickX_, mouseClickY_);
        }

        // Create and draw shader
        auto shader = currentShader_.makeShader(uniforms);
        if (shader) {
            SkPaint paint;
            paint.setShader(shader);
            canvas->drawRect(SkRect::MakeWH(width, height), paint);
        }
    }

    // Draw UI overlay
    char info[256];
    snprintf(info, sizeof(info), "[%s] %s (%d/%d)",
             currentCategory_.c_str(),
             currentShaderName_.c_str(),
             currentShaderIndex_ + 1,
             static_cast<int>(shaderFiles_.size()));
    drawText(canvas, info, 20, 30, 20, SK_ColorWHITE);

    // Instructions
    drawText(canvas, "LEFT/RIGHT: Change shader | ESC: Quit",
             20, height - 20, 14, SK_ColorGRAY);

    // Lygia attribution
    drawText(canvas, "Lygia Shader Library - lygia.xyz",
             20, height - 40, 12, SkColorSetRGB(100, 100, 120));
}

void LygiaDemo::onEvent(const mgfx::Event& event) {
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
            }
            break;

        case mgfx::Event::Type::MouseMotion:
            mouseX_ = event.motion.x * window_->displayScale();
            mouseY_ = event.motion.y * window_->displayScale();
            break;

        case mgfx::Event::Type::MouseButtonDown:
            mouseDown_ = true;
            mouseClickX_ = event.button.x * window_->displayScale();
            mouseClickY_ = event.button.y * window_->displayScale();
            break;

        case mgfx::Event::Type::MouseButtonUp:
            mouseDown_ = false;
            break;

        default:
            break;
    }
}
