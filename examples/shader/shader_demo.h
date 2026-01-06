#pragma once

#include "mgfx.h"
#include "mgfx_resources.h"

#include <string>
#include <vector>

class SkCanvas;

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
};
