#pragma once

#include <filesystem>
#include <string>

namespace mgfx {
class ArgParser;
struct RunOptions;
}

namespace mgfx_cli {
int runRaster(const std::filesystem::path& script, const mgfx::ArgParser& args,
              const mgfx::RunOptions& options, const std::string& events);
}
