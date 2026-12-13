// Showcase Demo - MGFX visual feature showcase for video recording
// No UI overlays, designed for automated video capture
//
// Usage:
//   ./showcase_demo                           # Preview mode
//   ./showcase_demo --video out.mp4 --frames 3600 --headless  # Record 60s video
//   ./showcase_demo --width 1920 --height 1080  # Custom resolution

#include "showcase_demo.h"
#include "example_app.h"
#include <mgfx/mgfx_resources.h>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("showcase_demo", "MGFX visual showcase for video recording");
    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    // Default to 1080p for video quality
    mgfx::Config config;
    config.title = "MGFX Showcase";
    config.width = 1920;
    config.height = 1080;
    config.enableImGui = false;  // No UI for clean video recording

    // Apply command-line overrides
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    // ResourceManager loads embedded shaders
    mgfx::ResourceManager resources("examples/shader/shaders");
    ShowcaseDemo demo(*ctx, resources);

    ctx->run(args.toRunOptions());
    return 0;
}
