#pragma once
#include "params.h"

#include <filesystem>
#include <string>
#include <cstdint>
#include <optional>
#include <vector>

namespace mgfx {
class ArgParser;
struct RunOptions;
}

namespace mgfx_cli {
struct RenderOptions {
    Preset preset;
    int width = 800, height = 600, fps = 60, frames = 1;
    std::optional<uint32_t> seed;
    std::optional<double> seconds;
    std::string reference, diff;
    int tolerance = 0, allowed = 0;
    bool json = false;
    bool movie = false;
    size_t sequence = std::string::npos;
    std::string events, output;
};

RenderOptions parseRender(const std::vector<std::string>& args, bool testing);
int serve();
int render(const std::filesystem::path& script, const RenderOptions& options);
int runRaster(const std::filesystem::path& script, const mgfx::ArgParser& args,
              const mgfx::RunOptions& options, const std::string& events, const Preset& preset);
}
