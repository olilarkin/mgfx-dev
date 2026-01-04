#pragma once

#include "mgfx.h"

#include <string>
#include <vector>

class SkCanvas;

class LygiaDemo {
public:
    explicit LygiaDemo(mgfx::Context& ctx, const std::string& shaderDir,
                       const std::string& initialShader = "");
    ~LygiaDemo();

    // Non-copyable
    LygiaDemo(const LygiaDemo&) = delete;
    LygiaDemo& operator=(const LygiaDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    // Accessors for ImGui
    const std::string& currentShaderName() const { return currentShaderName_; }
    const std::string& currentCategory() const { return currentCategory_; }
    int shaderCount() const { return static_cast<int>(shaderFiles_.size()); }
    int currentIndex() const { return currentShaderIndex_ + 1; }

private:
    void loadShaders();
    void loadShader(int index);
    void nextShader();
    void prevShader();
    std::string categorizeShader(const std::string& name) const;

    mgfx::Window* window_;
    std::string shaderDir_;
    bool shouldClose_ = false;
    float time_ = 0.0f;

    // Mouse tracking for iMouse uniform
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    float mouseClickX_ = 0.0f;
    float mouseClickY_ = 0.0f;
    bool mouseDown_ = false;

    // Shader collection
    struct ShaderInfo {
        std::string name;
        std::string path;
        std::string category;
    };
    std::vector<ShaderInfo> shaderFiles_;
    int currentShaderIndex_ = 0;

    // Current loaded shader
    mgfx::RuntimeShader currentShader_;
    std::string currentShaderName_;
    std::string currentCategory_;
    std::string shaderError_;
};
