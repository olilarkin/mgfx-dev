#pragma once
#include <filesystem>
#include <string>

namespace mgfx { class JsContext; }
namespace mgfx_cli {
void transpile(const std::filesystem::path& input, const std::filesystem::path& output,
               const std::filesystem::path& root = {},
               const std::filesystem::path& package = {});
bool loadSketch(mgfx::JsContext& js, const std::filesystem::path& path);
bool mapLocation(std::string& file, int& line, int& column);
}
