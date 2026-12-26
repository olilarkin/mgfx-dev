#include "typescript.h"
#include "bundle.h"
#include <mgfx/mgfx_js.h>
#include "tool.h"
#include "../../src/js/mgfx_js_modules.h"
#include <choc/text/choc_JSON.h>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <optional>
#include <vector>

namespace mgfx_cli {
thread_local SourceMap activeSourceMap;
namespace {

auto readMap(const fs::path& script) {
    std::ifstream in(script.string() + ".map");
    if (!in) throw std::runtime_error("Missing TypeScript source map");
    return choc::json::parse(std::string(std::istreambuf_iterator<char>(in), {}));
}

// Source map v3 encodes each field as a signed delta in base64 VLQ.
bool delta(std::string_view& text, int& field) {
    constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int64_t value = 0;
    for (int shift = 0; shift <= 30 && !text.empty(); shift += 5) {
        auto n = digits.find(text.front());
        if (n == digits.npos) return false;
        text.remove_prefix(1);
        value |= static_cast<int64_t>(n & 31) << shift;
        if (!(n & 32)) {
            auto sum = field + ((value & 1) ? -(value >> 1) : value >> 1);
            if (sum < 0 || sum >= std::numeric_limits<int>::max()) return false;
            field = static_cast<int>(sum);
            return true;
        }
    }
    return false;
}

#ifdef _WIN32
// CreateProcess only adds .exe to a bare name, but npm puts esbuild.cmd on PATH.
// Prefer the executable behind it: SDL garbles spaces in batch file arguments,
// and npm's Node wrapper appends a stack trace to esbuild's errors.
std::string findNpmEsbuild() {
    const char* value = SDL_getenv("PATH");
    std::string_view paths = value ? value : "";
    while (!paths.empty()) {
        auto entry = paths.substr(0, paths.find(';'));
        paths.remove_prefix(std::min(entry.size() + 1, paths.size()));
        if (entry.empty()) continue;
        std::error_code error;
        const fs::path dir(std::u8string(entry.begin(), entry.end()));
        if (!fs::exists(dir / "esbuild.cmd", error)) continue;
        // Global install, flattened global install, then a project's node_modules/.bin.
        for (auto modules : {"node_modules/esbuild/node_modules", "node_modules", ".."})
            for (auto package : {"win32-x64", "win32-arm64", "win32-ia32"}) {
                auto exe = dir / modules / "@esbuild" / package / "esbuild.exe";
                if (!fs::exists(exe, error)) continue;
                auto text = exe.make_preferred().u8string();
                return {text.begin(), text.end()};
            }
        break;
    }
    return "esbuild.cmd";
}
#endif
}

bool mapLocation(std::string& file, int& line, int& column) {
    const auto& active = activeSourceMap;
    if (active.generated.empty() || fs::path(file).filename() != active.generated || !line) return false;
    int row = 1, col = 0, index = 0, original = 0, offset = 0;
    std::string_view text = active.mappings;
    bool found = false;
    const int target = column, targetRow = line;
    while (!text.empty()) {
        if (text.front() == ';') {
            if (row == targetRow) break;
            ++row;
            col = 0;
            text.remove_prefix(1);
            continue;
        }
        if (text.front() == ',') { text.remove_prefix(1); continue; }
        auto segment = text.substr(0, text.find_first_of(",;"));
        text.remove_prefix(segment.size());
        if (!delta(segment, col)) break;
        if (row == targetRow && col >= target && target) break;
        if (segment.empty()) continue;
        if (!delta(segment, index) || !delta(segment, original) || !delta(segment, offset) ||
            static_cast<size_t>(index) >= active.sources.size()) break;
        if (row == targetRow) {
            file = (active.directory / active.sources[index]).lexically_normal().generic_string();
            line = original + 1;
            column = offset + 1;
            found = true;
            if (!target) break;
        }
    }
    return found;
}

fs::path transpile(const fs::path& input, const fs::path& output, const fs::path& root,
                   const fs::path& package) {
    const char* tool = SDL_getenv("MGFX_ESBUILD");
    auto entry = fs::canonical(input);
    auto src = entry.string();
    auto dest = "--outfile=" + (fs::canonical(output.parent_path()) / output.filename()).string();
    // Keep the bare import for the same native adapter as JavaScript. Use
    // esbuild's output graph so unused/type-only imports cost no bundle space.
    auto pixi = mgfx::js_detail::findPackage(entry.parent_path(), "pixi.js");
    auto meta = "--metafile=" + output.string() + ".meta.json";
    std::vector<const char*> args{tool && *tool ? tool : "esbuild", src.c_str(), "--bundle", "--platform=neutral",
        pixi.empty() ? "--format=iife" : "--format=esm", "--target=es2022", "--sourcemap=external",
        "--sources-content=false", "--log-level=error", "--color=false", dest.c_str()};
    if (!pixi.empty()) {
        args.push_back("--external:pixi.js");
        args.push_back(meta.c_str());
    }
    args.push_back(nullptr);
    constexpr auto missing = "TypeScript needs esbuild on PATH or MGFX_ESBUILD";
    auto run = [&] {
#ifdef _WIN32
        if (!(tool && *tool)) {
            try {
                return runTool(args.data(), missing);
            } catch (const std::runtime_error&) {
                // No esbuild.exe on PATH: try an npm installation.
            }
            auto npmTool = findNpmEsbuild();
            args[0] = npmTool.c_str();
            return runTool(args.data(), missing);
        }
#endif
        return runTool(args.data(), missing);
    };
    auto [status, errors] = run();
    if (status != 0) {
        // esbuild uses a separate indented line for the first source location.
        auto start = errors.find("\n    ");
        std::string location;
        if (start != errors.npos) {
            start += 5;
            auto end = errors.find_first_of("\r\n", start);
            if (end != errors.npos && end > start && errors[end - 1] == ':') {
                location = errors.substr(start, end - start - 1);
                // esbuild uses a zero-based column.
                auto colon = location.rfind(':');
                if (colon != location.npos) {
                    auto offset = std::strtol(location.c_str() + colon + 1, nullptr, 10);
                    if (offset >= 0 && offset < std::numeric_limits<int>::max())
                        location.replace(colon + 1, std::string::npos, std::to_string(offset + 1));
                }
            }
        }
        throw ModuleError(errors.empty() ? "esbuild failed" : errors, location);
    }
    auto map = readMap(output);
    auto names = choc::value::createEmptyArray();
    for (auto item : map["sources"]) {
        auto path = (fs::canonical(output.parent_path()) / item.getString()).lexically_normal();
        if (!root.empty()) {
            // These sources are folded into the generated module and absent
            // from the file list used by bundle::write's overlap check.
            if (overlapsOutput(package, path))
                throw std::runtime_error("Output overlaps TypeScript dependency: " + path.string());
            auto underRoot = fs::canonical(path).lexically_relative(root);
            if (underRoot.empty() || *underRoot.begin() == "..")
                throw std::runtime_error("TypeScript dependency outside --root: " + path.string());
        }
        auto relative = path.lexically_relative(fs::canonical(input).parent_path());
        names.addArrayElement(relative.empty() ? path.filename().string() : relative.generic_string());
    }
    map.setMember("sources", names);
    std::ofstream out(output.string() + ".map");
    if (!(out << choc::json::toString(map)).flush()) throw std::runtime_error("Cannot write source map");
    if (!pixi.empty()) {
        std::ifstream in(output.string() + ".meta.json");
        auto graph = choc::json::parse(std::string(std::istreambuf_iterator<char>(in), {}));
        for (auto file : graph["outputs"])
            for (auto dependency : file["imports"])
                if (dependency["path"].getString() == "pixi.js") return pixi / "dist/pixi.mjs";
    }
    return {};
}

bool loadSketch(mgfx::JsContext& js, const fs::path& path) {
    auto& active = activeSourceMap;
    active = {};
    auto script = path;
    std::optional<bundle::TempDirectory> temp;
    if (path.extension() == ".ts") {
        temp.emplace(fs::temp_directory_path());
        script = temp->path / (path.filename().string() + ".js");
        auto pixi = transpile(path, script);
        if (!pixi.empty()) {
            auto dest = temp->path / "node_modules/pixi.js/dist/pixi.mjs";
            fs::create_directories(dest.parent_path());
            fs::copy_file(pixi, dest);
        }
    }
    if (script.string().ends_with(".ts.js") && fs::exists(script.string() + ".map")) {
        auto map = readMap(script);
        active.generated = script.filename().string();
        active.directory = path.parent_path();
        active.mappings = map["mappings"].getString();
        for (auto name : map["sources"]) active.sources.emplace_back(name.getString());
    }
    return js.loadModule(script);
}
}
