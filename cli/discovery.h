#pragma once

#include "mgfx_types.h"
#include "diagnostics.h"
#include "../src/js/mgfx_json.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace mgfx_cli {
namespace discovery {
using mgfx::js_detail::jsonString;

inline void init(const std::filesystem::path& dir) {
    if (!std::filesystem::create_directory(dir))
        throw std::runtime_error("Choose a new project directory");
    auto write = [&](std::string_view name, std::string_view content) {
        std::ofstream out(dir / name, std::ios::binary);
        if (!(out << content).flush()) throw std::runtime_error("Cannot write " + std::string(name));
    };
    write("sketch.js", R"JS(const rainbow = new RuntimeShader(`
    uniform float time;
    half4 main(float2 p) {
        float stripe = floor((p.x + 0.5 * p.y - time * 48.0) / 8.0);
        float3 rgb = 0.6 + 0.4 * cos((stripe + float3(0, -2, 2)) * 1.0472);
        return half4(rgb, 1);
    }
`);

/** @param {number} ms */
function draw(ms) {
    const { width, height } = canvas;
    ctx.clearRect(0, 0, width, height);
    ctx.font = "bold 64px sans-serif";
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText("mgfx", width / 2, height / 2);

    // Keep the stripes inside the letters, then paint behind them.
    ctx.globalCompositeOperation = "source-in";
    rainbow.setUniform("time", ms / 1000);
    ctx.fillRectWithShader(rainbow, 0, 0, width, height);
    ctx.globalCompositeOperation = "destination-over";
    ctx.fillStyle = "#182033";
    ctx.fillRect(0, 0, width, height);
    ctx.globalCompositeOperation = "source-over";

    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
)JS");
    write("mgfx.d.ts", mgfxTypes);
    write("jsconfig.json", R"({
  "compilerOptions": {
    "target": "ES2022", "module": "ESNext", "lib": ["ES2022"], "types": [],
    "strict": true, "noEmit": true, "allowJs": true, "checkJs": true
  },
  "include": ["mgfx.d.ts", "sketch.*"]
}
)");
    std::cout << "Created " << dir << "\nFrom that directory run mgfx run sketch.js\n";
}

// Index top-level declarations in the same file exported by mgfx types.
// Balance braces so object-returning methods and inline types stay intact.
inline void docs(std::string_view symbol, bool json) {
    std::string_view rest = mgfxTypes;
    std::string result;
    while (!rest.empty()) {
        auto line = rest.substr(0, rest.find('\n'));
        auto header = line;
        if (header.starts_with("declare ")) header.remove_prefix(8);
        auto kind = header.substr(0, header.find(' '));
        if (kind == "class" || kind == "interface" || kind == "function" || kind == "const" ||
            kind == "namespace" || kind == "type" || kind == "let" || kind == "var") {
            header.remove_prefix(kind.size() + 1);
            auto name = header.substr(0, header.find_first_of(" (:<="));
            int depth = 0;
            size_t end = 0;
            for (; end < rest.size(); ++end) {
                if (rest[end] == '{') ++depth;
                if (rest[end] == '}') --depth;
                if (rest[end] == '\n' && depth == 0) break;
            }
            line = rest.substr(0, end);
            if (symbol.empty() || symbol == name) {
                if (!result.empty()) result += json ? "," : "\n";
                if (json) {
                    result += R"({"name":)" + jsonString(name) + R"(,"kind":)" + jsonString(kind);
                    if (!symbol.empty()) result += R"(,"declaration":)" + jsonString(line);
                    result += "}";
                } else result += symbol.empty() ? name : line;
            }
        }
        rest.remove_prefix(std::min(rest.size(), line.size() + 1));
    }
    if (result.empty()) throw std::runtime_error("Unknown API symbol " + std::string(symbol));
    if (json) std::cout << R"({"schemaVersion":1,"symbols":[)" << result << "]}\n";
    else std::cout << result << '\n';
}
}

inline void discover(std::string_view command, std::vector<std::string> args) {
    using namespace discovery;
    if (command == "init") {
        if (args.size() != 1 || args.front().empty() || args.front().starts_with('-'))
            throw std::runtime_error("Expected mgfx init <new-directory>");
        return init(args.front());
    }
    bool json = std::erase(args, "--json") != 0;
    if (json) enableJsonDiagnostics();
    if (args.size() > 1) throw std::runtime_error("Expected at most one name");
    docs(args.empty() ? "" : args.front(), json);
}
}
