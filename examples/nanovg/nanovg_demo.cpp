#include "nanovg_demo.h"
#include "nanovg.h"
#include "nanovg_wgpu.h"
#include "demo.h"
#include <cmath>
#include <cstdio>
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
        fprintf(stderr, "Failed to create NanoVG context\n");
        return;
    }

    // Set surface format
    nvgSetSurfaceFormat(vg_, window_->surfaceFormat());

    // Allocate and load demo data
    demoData_ = new DemoData();
    memset(demoData_, 0, sizeof(DemoData));

    if (loadAssets() != 0) {
        fprintf(stderr, "Warning: Failed to load some demo assets, demo may be incomplete\n");
    }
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
            printf("Could not load %s.\n", file);
            // Continue loading other assets even if some fail
        }
    }

    // Load fonts
    char fontPath[256];

    snprintf(fontPath, sizeof(fontPath), "%s/entypo.ttf", basePath);
    demoData_->fontIcons = nvgCreateFont(vg_, "icons", fontPath);
    if (demoData_->fontIcons == -1) {
        printf("Could not add font icons from %s.\n", fontPath);
    }

    snprintf(fontPath, sizeof(fontPath), "%s/Roboto-Regular.ttf", basePath);
    demoData_->fontNormal = nvgCreateFont(vg_, "sans", fontPath);
    if (demoData_->fontNormal == -1) {
        printf("Could not add font sans from %s.\n", fontPath);
    }

    snprintf(fontPath, sizeof(fontPath), "%s/Roboto-Bold.ttf", basePath);
    demoData_->fontBold = nvgCreateFont(vg_, "sans-bold", fontPath);
    if (demoData_->fontBold == -1) {
        printf("Could not add font sans-bold from %s.\n", fontPath);
    }

    snprintf(fontPath, sizeof(fontPath), "%s/NotoEmoji-Regular.ttf", basePath);
    demoData_->fontEmoji = nvgCreateFont(vg_, "emoji", fontPath);
    if (demoData_->fontEmoji == -1) {
        printf("Could not add font emoji from %s.\n", fontPath);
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

void NanoVGDemo::onRender(WGPURenderPassEncoder encoder) {
    if (!vg_ || !demoData_) return;

    // Update time
    time_ += 1.0f / 60.0f;

    float width = static_cast<float>(window_->width());
    float height = static_cast<float>(window_->height());
    float pixelRatio = static_cast<float>(window_->pixelWidth()) / width;

    // Bind render pass
    nvgBindRenderPass(vg_, encoder);

    // Begin frame
    nvgBeginFrame(vg_, width, height, pixelRatio);

    // Draw background (matches OpenGL demo's glClearColor(0.3, 0.3, 0.32, 1.0))
    nvgBeginPath(vg_);
    nvgRect(vg_, 0, 0, width, height);
    nvgFillColor(vg_, nvgRGBf(0.3f, 0.3f, 0.32f));
    nvgFill(vg_);

    // Render the full NanoVG demo
    renderDemo(vg_, mx_, my_, width, height, time_, blowup_ ? 1 : 0, demoData_);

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
    ImGui::End();
#endif
}
