#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_resources.h>

#include "include/core/SkRefCnt.h"

#include <string>
#include <vector>

class SkCanvas;
class SkImage;
class SkShader;

class ShaderDemo {
public:
    explicit ShaderDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources);
    ~ShaderDemo();

    // Non-copyable
    ShaderDemo(const ShaderDemo&) = delete;
    ShaderDemo& operator=(const ShaderDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    // Load a shader from a file path (for drag-and-drop)
    void loadShaderFromFile(const std::string& path);

    // Select a shader by name
    void selectShader(const std::string& name);

    // Load an image for liquid glass effect
    void loadLiquidGlassImage(const std::string& path);

private:
    void loadEmbeddedShaders();
    void loadShader(int index);
    void nextShader();
    void prevShader();

    mgfx::Window* window_;
    mgfx::ResourceManager& resources_;
    bool shouldClose_ = false;
    float time_ = 0.0f;

    // Shader collection
    struct ShaderInfo {
        std::string name;
        std::string path;      // Virtual path (res://) or filesystem path
        bool isEmbedded;       // True if loaded from embedded resources
    };
    std::vector<ShaderInfo> shaderFiles_;
    int currentShaderIndex_ = 0;

    // Current loaded shader
    mgfx::RuntimeShader currentShader_;
    std::string currentShaderName_;
    std::string shaderError_;

    // Color filter for demo
    mgfx::RuntimeShader grayscaleFilter_;
    float filterStrength_ = 0.0f;
    bool applyFilter_ = false;

    // Mouse tracking for interactive shaders
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;

    // Image shader for liquid glass effect
    sk_sp<SkShader> liquidGlassImageShader_;
    sk_sp<SkImage> liquidGlassImage_;
    void createLiquidGlassImage();
};
