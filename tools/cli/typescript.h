#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace mgfx { class JsContext; }
namespace mgfx_cli {
struct SourceMap {
    std::filesystem::path directory;
    std::string generated, mappings;
    std::vector<std::string> sources;
};
// Keep diagnostics paired with the running sketch across speculative reloads.
extern thread_local SourceMap activeSourceMap;

// Returns the on-disk Pixi distribution if the emitted module imports it.
std::filesystem::path transpile(const std::filesystem::path& input, const std::filesystem::path& output,
                               const std::filesystem::path& root = {},
                               const std::filesystem::path& package = {});
bool loadSketch(mgfx::JsContext& js, const std::filesystem::path& path);
bool mapLocation(std::string& file, int& line, int& column);
}
