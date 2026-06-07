#include "lygia_demo.h"
#include "skia_utils.h"

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"

// SDL for key codes
#include <SDL3/SDL_keycode.h>

// File system
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

using mgfx::drawText;
using mgfx::getBaseName;

// List of embedded shader names (without .sksl extension)
static const char* kEmbeddedShaders[] = {
    "fbm_clouds",
    "hue_rotation",
    "noise_terrain",
    "palette_waves",
    "sdf_flower",
    "sdf_morphing",
    "sdf_neon_glow",
    "sdf_shapes",
    "simplex_flow",
    "voronoi_cells",
    "worley_texture",
};

LygiaDemo::LygiaDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources,
                     const std::string& initialShader)
    : window_(ctx.windows()[0]), resources_(resources) {

    loadEmbeddedShaders();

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

void LygiaDemo::loadEmbeddedShaders() {
    shaderFiles_.clear();

    // Load embedded shaders
    for (const char* name : kEmbeddedShaders) {
        std::string virtualPath = std::string("res://") + name + ".sksl";
        if (resources_.exists(virtualPath)) {
            ShaderInfo info;
            info.name = name;
            info.path = virtualPath;
            info.category = categorizeShader(name);
            info.isEmbedded = true;
            shaderFiles_.push_back(info);
        }
    }

    // Sort by category then name
    std::sort(shaderFiles_.begin(), shaderFiles_.end(),
              [](const ShaderInfo& a, const ShaderInfo& b) {
                  if (a.category != b.category) {
                      return a.category < b.category;
                  }
                  return a.name < b.name;
              });

    printf("Loaded %zu embedded Lygia shaders\n", shaderFiles_.size());
    for (const auto& info : shaderFiles_) {
        printf("  [%s] %s\n", info.category.c_str(), info.name.c_str());
    }
}

void LygiaDemo::loadShaderFromFile(const std::string& path) {
    // Check if it's a .sksl file
    if (path.size() < 5 || path.substr(path.size() - 5) != ".sksl") {
        shaderError_ = "Not a .sksl file: " + path;
        printf("%s\n", shaderError_.c_str());
        return;
    }

    // Load shader source from file
    std::ifstream file(path);
    if (!file) {
        shaderError_ = "Failed to open: " + path;
        printf("%s\n", shaderError_.c_str());
        return;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string source = buffer.str();

    // Get shader name from filename
    std::string name = getBaseName(path);

    // Try to compile
    auto result = mgfx::RuntimeShader::MakeShader(source);
    if (result.ok()) {
        currentShader_ = std::move(*result);
        currentShaderName_ = name + " (dropped)";
        currentCategory_ = categorizeShader(name);
        shaderError_.clear();

        // Add to shader list if not already there
        bool found = false;
        for (size_t i = 0; i < shaderFiles_.size(); i++) {
            if (shaderFiles_[i].path == path) {
                currentShaderIndex_ = static_cast<int>(i);
                found = true;
                break;
            }
        }
        if (!found) {
            ShaderInfo info;
            info.name = name;
            info.path = path;
            info.category = categorizeShader(name);
            info.isEmbedded = false;
            shaderFiles_.push_back(info);
            currentShaderIndex_ = static_cast<int>(shaderFiles_.size()) - 1;
        }

        printf("Loaded dropped shader: [%s] %s\n", currentCategory_.c_str(), name.c_str());
        printf("  Uniforms:\n");
        for (const auto& u : currentShader_.uniforms()) {
            printf("    %s (type=%d, offset=%zu)\n",
                   u.name.c_str(), static_cast<int>(u.type), u.offset);
        }
    } else {
        shaderError_ = name + ": " + result.error;
        printf("Failed to compile %s: %s\n", name.c_str(), result.error.c_str());
    }
}

void LygiaDemo::loadShader(int index) {
    if (index < 0 || index >= static_cast<int>(shaderFiles_.size())) {
        return;
    }

    currentShaderIndex_ = index;
    const auto& info = shaderFiles_[index];

    std::string source;
    if (info.isEmbedded) {
        // Load from embedded resources
        source = resources_.loadString(info.path);
    } else {
        // Load from filesystem
        std::ifstream file(info.path);
        if (file) {
            std::stringstream buffer;
            buffer << file.rdbuf();
            source = buffer.str();
        }
    }

    if (source.empty()) {
        shaderError_ = info.name + ": Failed to load source";
        printf("Failed to load %s\n", info.name.c_str());
        return;
    }

    auto result = mgfx::RuntimeShader::MakeShader(source);
    if (result.ok()) {
        currentShader_ = std::move(*result);
        currentShaderName_ = info.name;
        if (!info.isEmbedded) {
            currentShaderName_ += " (file)";
        }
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
        // Draw error message (scaled for HiDPI, logical coords)
        const float s = window_->effectiveScale();
        canvas->save();
        canvas->scale(s, s);
        drawText(canvas, "Shader Error:", 20, 50, 24, SK_ColorRED);
        drawText(canvas, shaderError_.c_str(), 20, 80, 16, SK_ColorWHITE);
        canvas->restore();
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

    // Draw UI overlay (scaled for HiDPI; shader stays at native pixel resolution)
    const float s = window_->effectiveScale();
    const float lh = static_cast<float>(window_->height());
    canvas->save();
    canvas->scale(s, s);

    char info[256];
    snprintf(info, sizeof(info), "[%s] %s (%d/%d)",
             currentCategory_.c_str(),
             currentShaderName_.c_str(),
             currentShaderIndex_ + 1,
             static_cast<int>(shaderFiles_.size()));
    drawText(canvas, info, 20, 30, 20, SK_ColorWHITE);

    // Instructions
    drawText(canvas, "LEFT/RIGHT: Change shader | Drop .sksl files to load",
             20, lh - 20, 14, SK_ColorGRAY);

    // Lygia attribution
    drawText(canvas, "Lygia Shader Library - lygia.xyz",
             20, lh - 40, 12, SkColorSetRGB(100, 100, 120));

    canvas->restore();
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

        case mgfx::Event::Type::DropFile:
            if (event.drop.data) {
                loadShaderFromFile(event.drop.data);
            }
            break;

        default:
            break;
    }
}
