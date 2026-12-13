#pragma once

#include <mgfx/mgfx.h>
#include <webgpu/webgpu.h>
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstring>

// Forward declarations
class Example;
using ExampleFactory = std::function<std::unique_ptr<Example>(mgfx::Context&)>;

// Helper function used by all examples
inline WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Set a centered square viewport covering the largest square that fits in a
// width x height render target. Lets 2D examples author geometry in NDC
// [-1,1]^2 without being stretched by the window's aspect ratio.
inline void setSquareViewport(WGPURenderPassEncoder pass, uint32_t width, uint32_t height) {
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float side = w < h ? w : h;
    wgpuRenderPassEncoderSetViewport(pass, (w - side) * 0.5f, (h - side) * 0.5f, side, side, 0.0f, 1.0f);
}

// Base class for all WebGPU examples
class Example {
public:
    virtual ~Example() = default;

    // Get example name for display
    virtual const char* name() const = 0;

    // Get example description
    virtual const char* description() const = 0;

    // Called every frame to render
    virtual void onRender(WGPURenderPassEncoder encoder) = 0;

    // Called every frame for animation updates (before render)
    virtual void onUpdate(float deltaTime) { (void)deltaTime; }

    // Called for ImGui controls specific to this example
    virtual void onImGui() {}

    // Handle window resize
    virtual void onResize(int width, int height) {
        (void)width;
        (void)height;
    }

    // Handle input events (mouse, keyboard, etc.)
    // Return true if the event was consumed
    virtual bool onEvent(const mgfx::Event& event) {
        (void)event;
        return false;
    }

    // Load a model (e.g., glTF) - only supported by some examples
    virtual bool loadModel(const std::string& path) {
        (void)path;
        return false;
    }

protected:
    Example() = default;
};

// Example category for organization
struct ExampleCategory {
    std::string name;
    std::vector<std::pair<std::string, ExampleFactory>> examples;
};

// Example registry to collect all available examples
class ExampleRegistry {
public:
    static ExampleRegistry& instance() {
        static ExampleRegistry registry;
        return registry;
    }

    void addCategory(const std::string& name) {
        // Check if category already exists (e.g., from REGISTER_EXAMPLE static init)
        for (const auto& cat : categories_) {
            if (cat.name == name) return;
        }
        categories_.push_back({name, {}});
    }

    void addExample(const std::string& categoryName, const std::string& name,
                    ExampleFactory factory) {
        for (auto& cat : categories_) {
            if (cat.name == categoryName) {
                cat.examples.emplace_back(name, std::move(factory));
                return;
            }
        }
        // Category not found, create it
        categories_.push_back({categoryName, {{name, std::move(factory)}}});
    }

    const std::vector<ExampleCategory>& categories() const { return categories_; }

private:
    ExampleRegistry() = default;
    std::vector<ExampleCategory> categories_;
};

// Helper macro to register examples
#define REGISTER_EXAMPLE(Category, Name, Class) \
    namespace { \
        struct Class##Registrar { \
            Class##Registrar() { \
                ExampleRegistry::instance().addExample( \
                    Category, Name, \
                    [](mgfx::Context& ctx) -> std::unique_ptr<Example> { \
                        return std::make_unique<Class>(ctx); \
                    }); \
            } \
        } g_##Class##Registrar; \
    }
