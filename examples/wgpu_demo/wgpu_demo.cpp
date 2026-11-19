#include "wgpu_demo.h"
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#include <SDL3/SDL_keycode.h>
#include <algorithm>
#include <cctype>

// Include all example headers
#include "examples/clear_screen.h"
#include "examples/triangle.h"
#include "examples/spinning_cube.h"
#include "examples/textured_quad.h"
#include "examples/instancing.h"
#include "examples/gradient.h"
#include "examples/points.h"
#include "examples/lines.h"
#include "examples/blending.h"
#include "examples/depth_test.h"
#include "examples/game_of_life.h"
#include "examples/two_cubes.h"
#include "examples/wireframe.h"
#include "examples/compute_boids.h"
#include "examples/cubemap.h"
#include "examples/fractal_cube.h"
#include "examples/shadow_mapping.h"
#include "examples/stencil_mask.h"
#include "examples/bloom.h"
#include "examples/particle_bloom.h"
#include "examples/aizawa_attractor.h"
#include "examples/stack_blur.h"
#include "examples/gltf_model.h"
#include "examples/pristine_grid.h"
#include "examples/deferred_rendering.h"
#include "examples/slug_text.h"
#include "examples/ink_fluid.h"
#include "examples/water_pool.h"
#include "examples/particle_liquid.h"
#include "examples/fft_ocean.h"

WgpuDemo::WgpuDemo(mgfx::Context& ctx) : ctx_(ctx) {
    lastFrameTime_ = std::chrono::high_resolution_clock::now();
    initializeExamples();

    // Select first example
    const auto& categories = ExampleRegistry::instance().categories();
    if (!categories.empty() && !categories[0].examples.empty()) {
        selectExample(0, 0);
    }
}

WgpuDemo::~WgpuDemo() = default;

void WgpuDemo::initializeExamples() {
    auto& registry = ExampleRegistry::instance();

    // Register all examples in categories
    registry.addCategory("Basics");
    registry.addExample("Basics", "Clear Screen",
        [](mgfx::Context& ctx) { return std::make_unique<ClearScreenExample>(ctx); });
    registry.addExample("Basics", "Triangle",
        [](mgfx::Context& ctx) { return std::make_unique<TriangleExample>(ctx); });
    registry.addExample("Basics", "Spinning Cube",
        [](mgfx::Context& ctx) { return std::make_unique<SpinningCubeExample>(ctx); });

    registry.addCategory("Textures");
    registry.addExample("Textures", "Textured Quad",
        [](mgfx::Context& ctx) { return std::make_unique<TexturedQuadExample>(ctx); });
    registry.addExample("Textures", "Cubemap",
        [](mgfx::Context& ctx) { return std::make_unique<CubemapExample>(ctx); });
    registry.addExample("Textures", "Fractal Cube",
        [](mgfx::Context& ctx) { return std::make_unique<FractalCubeExample>(ctx); });

    registry.addCategory("Advanced");
    registry.addExample("Advanced", "Instancing",
        [](mgfx::Context& ctx) { return std::make_unique<InstancingExample>(ctx); });
    registry.addExample("Advanced", "Two Cubes",
        [](mgfx::Context& ctx) { return std::make_unique<TwoCubesExample>(ctx); });
    registry.addExample("Advanced", "Depth Testing",
        [](mgfx::Context& ctx) { return std::make_unique<DepthTestExample>(ctx); });
    registry.addExample("Advanced", "Wireframe",
        [](mgfx::Context& ctx) { return std::make_unique<WireframeExample>(ctx); });
    registry.addExample("Advanced", "Shadow Mapping",
        [](mgfx::Context& ctx) { return std::make_unique<ShadowMappingExample>(ctx); });
    registry.addExample("Advanced", "Stencil Mask",
        [](mgfx::Context& ctx) { return std::make_unique<StencilMaskExample>(ctx); });
    registry.addExample("Advanced", "Deferred Rendering",
        [](mgfx::Context& ctx) { return std::make_unique<DeferredRenderingExample>(ctx); });
    registry.addExample("Advanced", "GLTF Model",
        [](mgfx::Context& ctx) { return std::make_unique<GltfModelExample>(ctx); });

    registry.addCategory("Effects");
    registry.addExample("Effects", "Animated Gradient",
        [](mgfx::Context& ctx) { return std::make_unique<GradientExample>(ctx); });
    registry.addExample("Effects", "Blending",
        [](mgfx::Context& ctx) { return std::make_unique<BlendingExample>(ctx); });
    registry.addExample("Effects", "Bloom",
        [](mgfx::Context& ctx) { return std::make_unique<BloomExample>(ctx); });
    registry.addExample("Effects", "Particle Bloom",
        [](mgfx::Context& ctx) { return std::make_unique<ParticleBloomExample>(ctx); });
    registry.addExample("Effects", "Aizawa Attractor",
        [](mgfx::Context& ctx) { return std::make_unique<AizawaAttractorExample>(ctx); });
    registry.addExample("Effects", "Pristine Grid",
        [](mgfx::Context& ctx) { return std::make_unique<PristineGridExample>(ctx); });

    registry.addCategory("Compute");
    registry.addExample("Compute", "Game of Life",
        [](mgfx::Context& ctx) { return std::make_unique<GameOfLifeExample>(ctx); });
    registry.addExample("Compute", "Boids",
        [](mgfx::Context& ctx) { return std::make_unique<ComputeBoidsExample>(ctx); });
    registry.addExample("Compute", "Stack Blur",
        [](mgfx::Context& ctx) { return std::make_unique<StackBlurExample>(ctx); });

    registry.addCategory("Fluids");
    registry.addExample("Fluids", "Ink Fluid",
        [](mgfx::Context& ctx) { return std::make_unique<InkFluidExample>(ctx); });
    registry.addExample("Fluids", "Water Pool",
        [](mgfx::Context& ctx) { return std::make_unique<WaterPoolExample>(ctx); });
    registry.addExample("Fluids", "Particle Liquid",
        [](mgfx::Context& ctx) { return std::make_unique<ParticleLiquidExample>(ctx); });
    registry.addExample("Fluids", "FFT Ocean",
        [](mgfx::Context& ctx) { return std::make_unique<FftOceanExample>(ctx); });

    registry.addCategory("Primitives");
    registry.addExample("Primitives", "Points",
        [](mgfx::Context& ctx) { return std::make_unique<PointsExample>(ctx); });
    registry.addExample("Primitives", "Lines",
        [](mgfx::Context& ctx) { return std::make_unique<LinesExample>(ctx); });

    registry.addCategory("Text");
    registry.addExample("Text", "Slug Text",
        [](mgfx::Context& ctx) { return std::make_unique<SlugTextExample>(ctx); });

}

void WgpuDemo::selectExample(int category, int example) {
    const auto& categories = ExampleRegistry::instance().categories();

    if (category < 0 || category >= static_cast<int>(categories.size())) return;
    if (example < 0 || example >= static_cast<int>(categories[static_cast<size_t>(category)].examples.size())) return;

    selectedCategory_ = category;
    selectedExample_ = example;

    // Create new example instance
    const auto& factory = categories[static_cast<size_t>(category)]
                              .examples[static_cast<size_t>(example)].second;
    currentExample_ = factory(ctx_);
}

bool WgpuDemo::selectExampleByName(const std::string& name) {
    const auto& categories = ExampleRegistry::instance().categories();

    // Case-insensitive search
    auto toLower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), ::tolower);
        return s;
    };
    std::string nameLower = toLower(name);

    for (size_t catIdx = 0; catIdx < categories.size(); catIdx++) {
        const auto& cat = categories[catIdx];
        for (size_t exIdx = 0; exIdx < cat.examples.size(); exIdx++) {
            if (toLower(cat.examples[exIdx].first) == nameLower) {
                selectExample(static_cast<int>(catIdx), static_cast<int>(exIdx));
                return true;
            }
        }
    }
    return false;
}

void WgpuDemo::onRender(WGPURenderPassEncoder encoder) {
    // Update timing
    auto now = std::chrono::high_resolution_clock::now();
    deltaTime_ = std::chrono::duration<float>(now - lastFrameTime_).count();
    lastFrameTime_ = now;

    // FPS calculation
    fpsAccumulator_ += deltaTime_;
    fpsFrameCount_++;
    if (fpsAccumulator_ >= 0.5f) {
        fps_ = static_cast<float>(fpsFrameCount_) / fpsAccumulator_;
        fpsAccumulator_ = 0.0f;
        fpsFrameCount_ = 0;
    }

    // Update and render current example
    if (currentExample_) {
        currentExample_->onUpdate(deltaTime_);
        currentExample_->onRender(encoder);
    }
}

void WgpuDemo::onImGui() {
#ifdef MGFX_HAS_IMGUI
    const auto& categories = ExampleRegistry::instance().categories();

    // Main menu bar
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Examples")) {
            for (size_t catIdx = 0; catIdx < categories.size(); catIdx++) {
                const auto& cat = categories[catIdx];
                if (ImGui::BeginMenu(cat.name.c_str())) {
                    for (size_t exIdx = 0; exIdx < cat.examples.size(); exIdx++) {
                        bool isSelected = (selectedCategory_ == static_cast<int>(catIdx) &&
                                           selectedExample_ == static_cast<int>(exIdx));
                        if (ImGui::MenuItem(cat.examples[exIdx].first.c_str(), nullptr, isSelected)) {
                            selectExample(static_cast<int>(catIdx), static_cast<int>(exIdx));
                        }
                    }
                    ImGui::EndMenu();
                }
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Show Description", nullptr, &showDescription_);
            ImGui::MenuItem("Show FPS", nullptr, &showFps_);
            ImGui::EndMenu();
        }

        // Show current example and FPS in menu bar
        if (currentExample_) {
            ImGui::Separator();
            ImGui::Text("%s", currentExample_->name());
        }
        if (showFps_) {
            ImGui::Separator();
            ImGui::Text("%.1f FPS", fps_);
        }

        ImGui::EndMainMenuBar();
    }

    // Example browser sidebar
    ImGui::SetNextWindowPos(ImVec2(10, 30), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(250, 400), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Examples")) {
        // Category tree
        for (size_t catIdx = 0; catIdx < categories.size(); catIdx++) {
            const auto& cat = categories[catIdx];
            ImGui::PushID(static_cast<int>(catIdx));

            ImGuiTreeNodeFlags nodeFlags = ImGuiTreeNodeFlags_DefaultOpen;
            if (selectedCategory_ == static_cast<int>(catIdx)) {
                nodeFlags |= ImGuiTreeNodeFlags_Selected;
            }

            if (ImGui::TreeNodeEx(cat.name.c_str(), nodeFlags)) {
                for (size_t exIdx = 0; exIdx < cat.examples.size(); exIdx++) {
                    bool isSelected = (selectedCategory_ == static_cast<int>(catIdx) &&
                                       selectedExample_ == static_cast<int>(exIdx));

                    ImGuiTreeNodeFlags leafFlags = ImGuiTreeNodeFlags_Leaf |
                                                    ImGuiTreeNodeFlags_NoTreePushOnOpen;
                    if (isSelected) {
                        leafFlags |= ImGuiTreeNodeFlags_Selected;
                    }

                    ImGui::PushID(static_cast<int>(exIdx));
                    ImGui::TreeNodeEx(cat.examples[exIdx].first.c_str(), leafFlags);
                    if (ImGui::IsItemClicked()) {
                        selectExample(static_cast<int>(catIdx), static_cast<int>(exIdx));
                    }
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    ImGui::End();

    // Example controls panel
    if (currentExample_) {
        ImGui::SetNextWindowPos(ImVec2(10, 440), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(250, 200), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Controls")) {
            if (showDescription_) {
                ImGui::TextWrapped("%s", currentExample_->description());
                ImGui::Separator();
            }
            currentExample_->onImGui();
        }
        ImGui::End();
    }
#endif
}

void WgpuDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;

        case mgfx::Event::Type::WindowResized:
            if (currentExample_) {
                currentExample_->onResize(event.window.data1, event.window.data2);
            }
            break;

        case mgfx::Event::Type::KeyDown:
        case mgfx::Event::Type::KeyUp:
            // Forward keyboard events to current example first
            if (currentExample_ && currentExample_->onEvent(event)) {
                break;  // Example handled it
            }
            // Navigate examples with arrow keys (only on KeyDown)
            if (event.type == mgfx::Event::Type::KeyDown && !ImGui::GetIO().WantCaptureKeyboard) {
                const auto& categories = ExampleRegistry::instance().categories();
                auto keycode = static_cast<uint32_t>(event.key.keycode);

                if (keycode == SDLK_DOWN || keycode == SDLK_RIGHT) {
                    // Next example
                    int newExample = selectedExample_ + 1;
                    int newCategory = selectedCategory_;

                    if (newExample >= static_cast<int>(categories[static_cast<size_t>(newCategory)].examples.size())) {
                        newExample = 0;
                        newCategory++;
                        if (newCategory >= static_cast<int>(categories.size())) {
                            newCategory = 0;
                        }
                    }
                    selectExample(newCategory, newExample);
                } else if (keycode == SDLK_UP || keycode == SDLK_LEFT) {
                    // Previous example
                    int newExample = selectedExample_ - 1;
                    int newCategory = selectedCategory_;

                    if (newExample < 0) {
                        newCategory--;
                        if (newCategory < 0) {
                            newCategory = static_cast<int>(categories.size()) - 1;
                        }
                        newExample = static_cast<int>(categories[static_cast<size_t>(newCategory)].examples.size()) - 1;
                    }
                    selectExample(newCategory, newExample);
                }
            }
            break;

        // Forward mouse events to current example first, then check ImGui
        case mgfx::Event::Type::MouseMotion:
        case mgfx::Event::Type::MouseButtonDown:
        case mgfx::Event::Type::MouseButtonUp:
        case mgfx::Event::Type::MouseWheel:
            if (currentExample_ && currentExample_->onEvent(event)) {
                break;  // Example handled it
            }
            // Fall through to default ImGui handling
            break;

        default:
            break;
    }
}
