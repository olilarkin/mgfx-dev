#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_resources.h>

#include <string>
#include <vector>

class SkCanvas;

class LygiaDemo {
public:
    explicit LygiaDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources,
                       const std::string& initialShader = "");
    ~LygiaDemo();

    // Non-copyable
    LygiaDemo(const LygiaDemo&) = delete;
    LygiaDemo& operator=(const LygiaDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    // Load a shader from a file path (for drag-and-drop)
    void loadShaderFromFile(const std::string& path);

    // Accessors for ImGui
    const std::string& currentShaderName() const { return currentShaderName_; }
    const std::string& currentCategory() const { return currentCategory_; }
    int shaderCount() const { return static_cast<int>(shaderFiles_.size()); }
    int currentIndex() const { return currentShaderIndex_ + 1; }

private:
    void loadEmbeddedShaders();
    void loadShader(int index);
    void nextShader();
    void prevShader();
    std::string categorizeShader(const std::string& name) const;

    mgfx::Window* window_;
    mgfx::ResourceManager& resources_;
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
        std::string path;      // Virtual path (res://) or filesystem path
        std::string category;
        bool isEmbedded;       // True if loaded from embedded resources
    };
    std::vector<ShaderInfo> shaderFiles_;
    int currentShaderIndex_ = 0;

    // Current loaded shader
    mgfx::RuntimeShader currentShader_;
    std::string currentShaderName_;
    std::string currentCategory_;
    std::string shaderError_;
};
