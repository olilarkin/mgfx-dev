#pragma once

#include "mgfx_types.h"
#include "diagnostics.h"
#include "../../src/js/mgfx_json.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace mgfx_cli {
namespace discovery {
using mgfx::js_detail::jsonString;

inline void init(const std::filesystem::path& dir, bool typescript) {
    if (!std::filesystem::create_directory(dir))
        throw std::runtime_error("Choose a new project directory");
    auto write = [&](std::string_view name, std::string_view content) {
        std::ofstream out(dir / name, std::ios::binary);
        if (!(out << content).flush()) throw std::runtime_error("Cannot write " + std::string(name));
    };
    const auto entry = typescript ? "sketch.ts" : "sketch.js";
    std::string sketch = R"JS(canvas.addEventListener("keydown", event => {
    if (event.key === "Escape") window.close();
});

const wave = new RuntimeShader(`
    uniform float time;
    uniform float2 center;
    uniform float size;

    half4 main(float2 p) {
        float2 uv = (p - center) / size;
        float pulse = 0.24 + 0.07 * sin(time * 3.0);
        float y = pulse * sin(uv.x * 5.0) * exp(-4.0 * uv.x * uv.x);

        // Stack three ribbons along the same curve.
        float3 d = abs(uv.y - y - float3(-0.09, 0.0, 0.09));
        float3 bands = 1.0 - smoothstep(float3(0.03), float3(0.05), d);
        bands *= 1.0 - smoothstep(0.70, 0.73, abs(uv.x));
        float3 color = float3(0.09, 0.12, 0.20)
                     + bands.r * float3(0.91, 0.16, 0.14)
                     + bands.g * float3(0.08, 0.79, 0.29)
                     + bands.b * float3(0.12, 0.38, 0.80);
        return half4(color, 1);
    }
`);

)JS";
    sketch += typescript ? "function draw(ms: number) {" : "/** @param {number} ms */\nfunction draw(ms) {";
    sketch += R"JS(
    const { width, height } = canvas;
    const size = Math.max(1, Math.floor(Math.min(width / 6, height / 3)));

    wave.setUniform("time", ms / 1000);
    wave.setUniform("center", width / 2 - 1.25 * size, height / 2);
    wave.setUniform("size", size);
    ctx.fillRectWithShader(wave, 0, 0, width, height);

    ctx.fillStyle = "white";
    ctx.font = `bold ${size}px sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText("mgfx", width / 2 + 0.9 * size, height / 2 - 0.08 * size);

    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
)JS";
    write(entry, sketch);
    write("mgfx.d.ts", mgfxTypes);
    std::string config = R"({
  "compilerOptions": {
    "target": "ES2022", "module": "ESNext", "lib": ["ES2022"], "types": [],
    "strict": true, "noEmit": true)";
    if (!typescript) config += R"(, "allowJs": true, "checkJs": true)";
    config += R"(
  },
  "include": ["mgfx.d.ts", "sketch.*"]
}
)";
    write(typescript ? "tsconfig.json" : "jsconfig.json", config);
    std::cout << "Created " << dir << "\nFrom that directory run mgfx run " << entry << '\n';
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
        const auto flags = std::erase_if(args, [](const auto& arg) {
            return arg == "--ts" || arg == "--typescript";
        });
        if (flags > 1 || args.size() != 1 || args.front().empty() || args.front().starts_with('-'))
            throw std::runtime_error("Expected mgfx init <new-directory> [--ts|--typescript]");
        return init(args.front(), flags != 0);
    }
    bool json = std::erase(args, "--json") != 0;
    if (json) enableJsonDiagnostics();
    if (args.size() > 1) throw std::runtime_error("Expected at most one name");
    docs(args.empty() ? "" : args.front(), json);
}
}
