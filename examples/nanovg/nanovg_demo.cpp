#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "nanovg_demo.h"
#include "nanovg.h"
#include "nanovg_wgpu.h"
#include "demo.h"
#include "mgfx_log.h"
#include <cmath>
#include <cstdlib>
#include <cstring>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

NanoVGDemo::NanoVGDemo(mgfx::Context& ctx)
    : window_(ctx.windows()[0]) {

    // Create NanoVG context with WebGPU backend
    vg_ = nvgCreateWGPU(ctx.device(), ctx.queue(), NVG_ANTIALIAS);
    if (!vg_) {
        mgfx::log::error("Failed to create NanoVG context");
        return;
    }

    // Set surface format
    nvgSetSurfaceFormat(vg_, window_->surfaceFormat());

    // Allocate and load demo data
    demoData_ = new DemoData();
    memset(demoData_, 0, sizeof(DemoData));

    if (loadAssets() != 0) {
        mgfx::log::warn("Failed to load some demo assets, demo may be incomplete");
    }

    // Initialize FPS graph
    initGraph(&fpsGraph_, GRAPH_RENDER_FPS, "Frame Time");
    prevTime_ = std::chrono::high_resolution_clock::now();
}

NanoVGDemo::~NanoVGDemo() {
    freeAssets();

    if (demoData_) {
        delete demoData_;
        demoData_ = nullptr;
    }

    if (vg_) {
        nvgDeleteWGPU(vg_);
        vg_ = nullptr;
    }
}

int NanoVGDemo::loadAssets() {
    if (!vg_ || !demoData_) return -1;

    // Asset base path - relative to working directory (project root)
    const char* basePath = "modules/nanovg/example";

    // Load images
    for (int i = 0; i < 12; i++) {
        char file[256];
        snprintf(file, sizeof(file), "%s/images/image%d.jpg", basePath, i + 1);
        demoData_->images[i] = nvgCreateImage(vg_, file, 0);
        if (demoData_->images[i] == 0) {
            mgfx::log::error("Could not load {}", file);
            // Continue loading other assets even if some fail
        }
    }

    // Load fonts
    char fontPath[256];

    snprintf(fontPath, sizeof(fontPath), "%s/entypo.ttf", basePath);
    demoData_->fontIcons = nvgCreateFont(vg_, "icons", fontPath);
    if (demoData_->fontIcons == -1) {
        mgfx::log::error("Could not add font icons from {}", fontPath);
    }

    snprintf(fontPath, sizeof(fontPath), "%s/Roboto-Regular.ttf", basePath);
    demoData_->fontNormal = nvgCreateFont(vg_, "sans", fontPath);
    if (demoData_->fontNormal == -1) {
        mgfx::log::error("Could not add font sans from {}", fontPath);
    }

    snprintf(fontPath, sizeof(fontPath), "%s/Roboto-Bold.ttf", basePath);
    demoData_->fontBold = nvgCreateFont(vg_, "sans-bold", fontPath);
    if (demoData_->fontBold == -1) {
        mgfx::log::error("Could not add font sans-bold from {}", fontPath);
    }

    snprintf(fontPath, sizeof(fontPath), "%s/NotoEmoji-Regular.ttf", basePath);
    demoData_->fontEmoji = nvgCreateFont(vg_, "emoji", fontPath);
    if (demoData_->fontEmoji == -1) {
        mgfx::log::error("Could not add font emoji from {}", fontPath);
    }

    // Add emoji as fallback font for text
    if (demoData_->fontNormal != -1 && demoData_->fontEmoji != -1) {
        nvgAddFallbackFontId(vg_, demoData_->fontNormal, demoData_->fontEmoji);
    }
    if (demoData_->fontBold != -1 && demoData_->fontEmoji != -1) {
        nvgAddFallbackFontId(vg_, demoData_->fontBold, demoData_->fontEmoji);
    }

    return 0;
}

void NanoVGDemo::freeAssets() {
    if (!vg_ || !demoData_) return;

    for (int i = 0; i < 12; i++) {
        if (demoData_->images[i] != 0) {
            nvgDeleteImage(vg_, demoData_->images[i]);
        }
    }
}

void NanoVGDemo::onRawRender(WGPUTextureView colorTarget, WGPUCommandEncoder encoder) {
    if (!vg_ || !demoData_) return;

    // Calculate frame time
    auto now = std::chrono::high_resolution_clock::now();
    float dt = std::chrono::duration<float>(now - prevTime_).count();
    prevTime_ = now;
    updateGraph(&fpsGraph_, dt);

    // Update animation time
    time_ += dt;

    float width = static_cast<float>(window_->width());
    float height = static_cast<float>(window_->height());
    float pixelRatio = static_cast<float>(window_->pixelWidth()) / width;

    // Bind color target for stencil-based rendering
    nvgBindColorTarget(vg_, colorTarget, encoder);

    // Begin frame
    nvgBeginFrame(vg_, width, height, pixelRatio);

    // Draw background (matches OpenGL demo's glClearColor(0.3, 0.3, 0.32, 1.0))
    nvgBeginPath(vg_);
    nvgRect(vg_, 0, 0, width, height);
    nvgFillColor(vg_, nvgRGBf(0.3f, 0.3f, 0.32f));
    nvgFill(vg_);

    // Render the full NanoVG demo
    renderDemo(vg_, mx_, my_, width, height, time_, blowup_ ? 1 : 0, demoData_);

    // Render FPS graph
    renderGraph(5, 5, &fpsGraph_);

    // End frame and flush
    nvgEndFrame(vg_);
}

void NanoVGDemo::onEvent(const mgfx::Event& event) {
    if (event.type == mgfx::Event::Type::MouseMotion) {
        mx_ = event.motion.x;
        my_ = event.motion.y;
    } else if (event.type == mgfx::Event::Type::WindowCloseRequested) {
        shouldClose_ = true;
    } else if (event.type == mgfx::Event::Type::KeyDown) {
        // Space to toggle blowup mode
        if (event.key.keycode == ' ') {
            blowup_ = !blowup_;
        }
    }
}

void NanoVGDemo::onImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGui::Begin("NanoVG Demo");
    ImGui::Text("NanoVG WebGPU Demo");
    ImGui::Separator();
    ImGui::Checkbox("Blowup (Space)", &blowup_);
    ImGui::Separator();
    ImGui::Text("Mouse: %.1f, %.1f", mx_, my_);
    ImGui::Text("Time: %.2f", time_);
    ImGui::Text("FPS: %.1f", 1.0f / getGraphAverage(&fpsGraph_));
    ImGui::End();
#endif
}

// Performance graph helper functions (from original nanovg demo)
void NanoVGDemo::initGraph(PerfGraph* graph, int style, const char* name) {
    memset(graph, 0, sizeof(PerfGraph));
    graph->style = style;
    strncpy(graph->name, name, sizeof(graph->name) - 1);
}

void NanoVGDemo::updateGraph(PerfGraph* graph, float frameTime) {
    graph->head = (graph->head + 1) % GRAPH_HISTORY_COUNT;
    graph->values[graph->head] = frameTime;
}

float NanoVGDemo::getGraphAverage(PerfGraph* graph) {
    float avg = 0;
    for (int i = 0; i < GRAPH_HISTORY_COUNT; i++) {
        avg += graph->values[i];
    }
    return avg / (float)GRAPH_HISTORY_COUNT;
}

void NanoVGDemo::renderGraph(float x, float y, PerfGraph* graph) {
    float avg = getGraphAverage(graph);
    float w = 200;
    float h = 35;
    char str[64];

    nvgBeginPath(vg_);
    nvgRect(vg_, x, y, w, h);
    nvgFillColor(vg_, nvgRGBA(0, 0, 0, 128));
    nvgFill(vg_);

    nvgBeginPath(vg_);
    nvgMoveTo(vg_, x, y + h);
    if (graph->style == GRAPH_RENDER_FPS) {
        for (int i = 0; i < GRAPH_HISTORY_COUNT; i++) {
            float v = 1.0f / (0.00001f + graph->values[(graph->head + i) % GRAPH_HISTORY_COUNT]);
            if (v > 80.0f) v = 80.0f;
            float vx = x + ((float)i / (GRAPH_HISTORY_COUNT - 1)) * w;
            float vy = y + h - ((v / 80.0f) * h);
            nvgLineTo(vg_, vx, vy);
        }
    } else if (graph->style == GRAPH_RENDER_PERCENT) {
        for (int i = 0; i < GRAPH_HISTORY_COUNT; i++) {
            float v = graph->values[(graph->head + i) % GRAPH_HISTORY_COUNT] * 1.0f;
            if (v > 100.0f) v = 100.0f;
            float vx = x + ((float)i / (GRAPH_HISTORY_COUNT - 1)) * w;
            float vy = y + h - ((v / 100.0f) * h);
            nvgLineTo(vg_, vx, vy);
        }
    } else {
        for (int i = 0; i < GRAPH_HISTORY_COUNT; i++) {
            float v = graph->values[(graph->head + i) % GRAPH_HISTORY_COUNT] * 1000.0f;
            if (v > 20.0f) v = 20.0f;
            float vx = x + ((float)i / (GRAPH_HISTORY_COUNT - 1)) * w;
            float vy = y + h - ((v / 20.0f) * h);
            nvgLineTo(vg_, vx, vy);
        }
    }
    nvgLineTo(vg_, x + w, y + h);
    nvgFillColor(vg_, nvgRGBA(255, 192, 0, 128));
    nvgFill(vg_);

    nvgFontFace(vg_, "sans");

    if (graph->name[0] != '\0') {
        nvgFontSize(vg_, 12.0f);
        nvgTextAlign(vg_, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgFillColor(vg_, nvgRGBA(240, 240, 240, 192));
        nvgText(vg_, x + 3, y + 3, graph->name, nullptr);
    }

    if (graph->style == GRAPH_RENDER_FPS) {
        nvgFontSize(vg_, 15.0f);
        nvgTextAlign(vg_, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
        nvgFillColor(vg_, nvgRGBA(240, 240, 240, 255));
        snprintf(str, sizeof(str), "%.2f FPS", 1.0f / avg);
        nvgText(vg_, x + w - 3, y + 3, str, nullptr);

        nvgFontSize(vg_, 13.0f);
        nvgTextAlign(vg_, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
        nvgFillColor(vg_, nvgRGBA(240, 240, 240, 160));
        snprintf(str, sizeof(str), "%.2f ms", avg * 1000.0f);
        nvgText(vg_, x + w - 3, y + h - 3, str, nullptr);
    } else if (graph->style == GRAPH_RENDER_PERCENT) {
        nvgFontSize(vg_, 15.0f);
        nvgTextAlign(vg_, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
        nvgFillColor(vg_, nvgRGBA(240, 240, 240, 255));
        snprintf(str, sizeof(str), "%.1f %%", avg * 1.0f);
        nvgText(vg_, x + w - 3, y + 3, str, nullptr);
    } else {
        nvgFontSize(vg_, 15.0f);
        nvgTextAlign(vg_, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
        nvgFillColor(vg_, nvgRGBA(240, 240, 240, 255));
        snprintf(str, sizeof(str), "%.2f ms", avg * 1000.0f);
        nvgText(vg_, x + w - 3, y + 3, str, nullptr);
    }
}
