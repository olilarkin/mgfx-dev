#pragma once

#include "mgfx.h"

#include <string>
#include <vector>

class SkCanvas;

class ShaderDemo {
public:
    explicit ShaderDemo(mgfx::Context& ctx, const std::string& shaderDir);
    ~ShaderDemo();

    // Non-copyable
    ShaderDemo(const ShaderDemo&) = delete;
    ShaderDemo& operator=(const ShaderDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    void loadShaders();
    void loadShader(int index);
    void nextShader();
    void prevShader();

    mgfx::Window* window_;
    std::string shaderDir_;
    bool shouldClose_ = false;
    float time_ = 0.0f;

    // Shader collection
    struct ShaderInfo {
        std::string name;
        std::string path;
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
