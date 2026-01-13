#include "shader_demo.h"
#include "skia_utils.h"

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"
#include "include/core/SkColorFilter.h"
#include "include/core/SkImage.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkGradientShader.h"
#include "include/gpu/graphite/Image.h"

// SDL for key codes
#include <SDL3/SDL_keycode.h>

// File system
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace fs = std::filesystem;

using mgfx::drawText;
using mgfx::getBaseName;

// List of embedded shader names (without .sksl extension)
static const char* kEmbeddedShaders[] = {
    "ether",
    "flame",
    "holographic",
    "hue_wheel",
    "iridescence",
    "julia",
    "liquid_glass",
    "mandelbrot",
    "matrix_rain",
    "metaballs",
    "neon_plasma",
    "plasma",
    "rainbow",
    "rings",
    "rn_plasma",
    "simplicity",
    "star_nest",
};

ShaderDemo::ShaderDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources)
    : window_(ctx.windows()[0]), resources_(resources) {

    // Initialize mouse position to center
    mouseX_ = static_cast<float>(window_->width()) / 2.0f;
    mouseY_ = static_cast<float>(window_->height()) / 2.0f;

    // Create image shader for liquid glass effect
    createLiquidGlassImage();

    loadEmbeddedShaders();

    // Load grayscale filter from embedded resources
    std::string filterSource = resources_.loadString("res://grayscale_filter.sksl");
    if (!filterSource.empty()) {
        auto filterResult = mgfx::RuntimeShader::MakeColorFilter(filterSource);
        if (filterResult.ok()) {
            grayscaleFilter_ = std::move(*filterResult);
        }
    }

    // Load first shader
    if (!shaderFiles_.empty()) {
        loadShader(0);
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

ShaderDemo::~ShaderDemo() = default;

void ShaderDemo::createLiquidGlassImage() {
    // Try to load the embedded default image for liquid glass effect
    auto image = resources_.loadImage("res://sloplugins.jpg");
    if (image) {
        printf("Loaded embedded liquid glass image: %dx%d\n",
               image->width(), image->height());
        liquidGlassImage_ = image;
        return;
    }

    // Fall back to a colorful gradient if embedded image not found
    printf("Embedded image not found, creating gradient background\n");
    const int width = 800;
    const int height = 600;

    SkPoint pts[2] = {{0, 0}, {static_cast<float>(width), static_cast<float>(height)}};
    SkColor colors[] = {
        SkColorSetRGB(64, 120, 192),   // Blue
        SkColorSetRGB(192, 96, 160),   // Purple
        SkColorSetRGB(64, 180, 120),   // Green
        SkColorSetRGB(220, 160, 80),   // Orange
    };

    liquidGlassImageShader_ = SkGradientShader::MakeLinear(
        pts, colors, nullptr, 4, SkTileMode::kClamp);
}

void ShaderDemo::loadLiquidGlassImage(const std::string& path) {
    auto image = resources_.loadImage(path);
    if (image) {
        printf("Image loaded: %dx%d\n", image->width(), image->height());
        // Store the CPU image - will upload to GPU in onRender
        liquidGlassImage_ = image;
        // Clear any cached GPU shader - will recreate with GPU image
        liquidGlassImageShader_ = nullptr;
        printf("Loaded liquid glass image: %s\n", path.c_str());
    } else {
        printf("Failed to load image: %s\n", path.c_str());
    }
}

void ShaderDemo::loadEmbeddedShaders() {
    shaderFiles_.clear();

    // Load embedded shaders
    for (const char* name : kEmbeddedShaders) {
        std::string virtualPath = std::string("res://") + name + ".sksl";
        if (resources_.exists(virtualPath)) {
            ShaderInfo info;
            info.name = name;
            info.path = virtualPath;
            info.isEmbedded = true;
            shaderFiles_.push_back(info);
        }
    }

    // Sort by name
    std::sort(shaderFiles_.begin(), shaderFiles_.end(),
              [](const ShaderInfo& a, const ShaderInfo& b) {
                  return a.name < b.name;
              });

    printf("Loaded %zu embedded shaders\n", shaderFiles_.size());
    for (const auto& info : shaderFiles_) {
        printf("  - %s\n", info.name.c_str());
    }
}

void ShaderDemo::loadShaderFromFile(const std::string& path) {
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
            info.isEmbedded = false;
            shaderFiles_.push_back(info);
            currentShaderIndex_ = static_cast<int>(shaderFiles_.size()) - 1;
        }

        printf("Loaded dropped shader: %s\n", name.c_str());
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

void ShaderDemo::loadShader(int index) {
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

void ShaderDemo::selectShader(const std::string& name) {
    for (size_t i = 0; i < shaderFiles_.size(); i++) {
        if (shaderFiles_[i].name == name) {
            loadShader(static_cast<int>(i));
            return;
        }
    }
    printf("Shader not found: %s\n", name.c_str());
    printf("Available shaders:\n");
    for (const auto& info : shaderFiles_) {
        printf("  %s\n", info.name.c_str());
    }
}

void ShaderDemo::onRender(SkCanvas* canvas) {
    // Use pixel dimensions for shader coordinates (accounts for HiDPI)
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Clear background
    canvas->clear(SkColorSetRGB(20, 20, 25));

    // Update time
    time_ += 0.016f;

    if (!shaderError_.empty()) {
        // Draw error message
        drawText(canvas, "Shader Error:", 20, 50, 24, SK_ColorRED);
        drawText(canvas, shaderError_.c_str(), 20, 80, 16, SK_ColorWHITE);
    } else if (currentShader_.isValid()) {
        // Set up uniforms - handle various naming conventions
        mgfx::UniformData uniforms;

        // Get HiDPI scale for mouse coordinate conversion
        float scale = static_cast<float>(window_->pixelWidth()) / static_cast<float>(window_->width());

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
        if (currentShader_.findUniform("uTime")) {
            uniforms.set("uTime", time_);
        }

        // Mouse position (scaled to pixel coordinates)
        float mousePixelX = mouseX_ * scale;
        float mousePixelY = mouseY_ * scale;
        if (currentShader_.findUniform("iMouse")) {
            auto* u = currentShader_.findUniform("iMouse");
            if (u->type == mgfx::UniformType::Float2) {
                uniforms.set("iMouse", mousePixelX, mousePixelY);
            } else {
                uniforms.set("iMouse", mousePixelX, mousePixelY, 0.0f, 0.0f);
            }
        }

        // Tilt (normalized -1 to 1 based on mouse position)
        if (currentShader_.findUniform("iTilt")) {
            float tiltX = (mouseX_ / static_cast<float>(window_->width()) - 0.5f) * 2.0f;
            float tiltY = (mouseY_ / static_cast<float>(window_->height()) - 0.5f) * 2.0f;
            uniforms.set("iTilt", tiltX, tiltY);
        }

        // Color uniforms with pleasant defaults
        if (currentShader_.findUniform("uColor")) {
            uniforms.set("uColor", 1.0f, 1.0f, 1.0f);  // White
        }
        if (currentShader_.findUniform("color1")) {
            uniforms.set("color1", 0.2f, 0.5f, 1.0f);  // Blue
        }
        if (currentShader_.findUniform("color2")) {
            uniforms.set("color2", 1.0f, 0.2f, 0.5f);  // Pink
        }

        // Speed/scale parameters with defaults
        if (currentShader_.findUniform("uSpeed")) {
            uniforms.set("uSpeed", 1.0f);
        }
        if (currentShader_.findUniform("uAmplitude")) {
            uniforms.set("uAmplitude", 0.1f);
        }
        if (currentShader_.findUniform("speed")) {
            uniforms.set("speed", 1.0f);
        }
        if (currentShader_.findUniform("scale")) {
            uniforms.set("scale", 1.0f);
        }
        if (currentShader_.findUniform("density")) {
            uniforms.set("density", 1.0f);
        }
        if (currentShader_.findUniform("intensity")) {
            uniforms.set("intensity", 1.0f);
        }

        // Hue wheel specific uniforms
        if (currentShader_.findUniform("c")) {
            uniforms.set("c", width / 2.0f, height / 2.0f);
        }
        if (currentShader_.findUniform("r")) {
            uniforms.set("r", std::min(width, height) / 2.0f);
        }

        // Liquid glass specific uniforms
        if (currentShader_.findUniform("glassDimensions")) {
            float glassSize = std::min(width, height) * 0.3f;
            uniforms.set("glassDimensions", glassSize, glassSize);
        }
        if (currentShader_.findUniform("blurIntensity")) {
            uniforms.set("blurIntensity", 4.0f);
        }

        // Create shader - with or without child shaders
        sk_sp<SkShader> shader;
        bool isLiquidGlass = currentShaderName_.find("liquid_glass") != std::string::npos;

        if (isLiquidGlass && liquidGlassImage_) {
            // Upload CPU image to GPU if not already done (required for Skia Graphite)
            auto* recorder = canvas->recorder();
            if (recorder && !liquidGlassImageShader_) {
                auto gpuImage = SkImages::TextureFromImage(recorder, liquidGlassImage_.get());
                if (gpuImage) {
                    float imgW = static_cast<float>(gpuImage->width());
                    float imgH = static_cast<float>(gpuImage->height());
                    // Scale image to fill canvas (stretches to fit)
                    SkMatrix matrix = SkMatrix::Scale(width / imgW, height / imgH);
                    SkSamplingOptions sampling(SkFilterMode::kLinear, SkMipmapMode::kLinear);
                    liquidGlassImageShader_ = gpuImage->makeShader(SkTileMode::kClamp, SkTileMode::kClamp, sampling, &matrix);
                    printf("Created image shader: %.0fx%.0f -> %.0fx%.0f\n", imgW, imgH, width, height);
                } else {
                    printf("Failed to upload image to GPU!\n");
                }
            }

            // Liquid glass needs the image as a child shader
            std::unordered_map<std::string, sk_sp<SkShader>> children;
            children["iChannel0"] = liquidGlassImageShader_;
            shader = currentShader_.makeShader(uniforms, children);
            if (!shader) {
                printf("Failed to create liquid glass shader with child!\n");
                shader = liquidGlassImageShader_;
            }
        } else {
            shader = currentShader_.makeShader(uniforms);
        }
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
    drawText(canvas, "LEFT/RIGHT: Change shader | F: Toggle filter | Drop .sksl files to load",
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

        case mgfx::Event::Type::MouseMotion:
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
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
