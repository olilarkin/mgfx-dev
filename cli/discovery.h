#pragma once

#include "mgfx_types.h"
#include "sketch_source.h"
#include "koi_source.h"
#include "escher_source.h"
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

constexpr auto canvasSource = R"JS(// Move the pointer to bring the orbit with you.
const speed = mgfx.param("speed", { default: 1, min: 0, max: 4 });
let x = canvas.width / 2, y = canvas.height / 2;
canvas.addEventListener("pointermove", e => { x = e.clientX; y = e.clientY; });

/** @param {number} ms */
function draw(ms) {
    ctx.fillStyle = "#0e1929";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    const radius = Math.min(canvas.width, canvas.height) * 0.25;
    for (let i = 0; i < 32; ++i) {
        const angle = speed.value * ms * 0.002 - i * 0.12;
        ctx.fillStyle = i === 0 ? "#fff5c3" : "#47ddbf";
        ctx.beginPath();
        ctx.arc(x + Math.cos(angle) * radius, y + Math.sin(angle) * radius,
                radius * (32 - i) / 400, 0, Math.PI * 2);
        ctx.fill();
    }
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
)JS";

constexpr auto shaderSource = R"JS(// A moving interference pattern in SkSL.
const shader = new RuntimeShader(
    "uniform float time;" +
    "half4 main(float2 p) {" +
    "  float wave = cos(p.x * 0.025 + time + 3.0 * sin(p.y * 0.02 - time));" +
    "  return half4(0.5 + 0.4 * wave, 0.35, 0.65 - 0.3 * wave, 1.0);" +
    "}"
);
/** @param {number} ms */
function draw(ms) {
    shader.setUniform("time", ms * 0.001).drawFullscreen();
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
)JS";

struct Example {
    std::string_view name, entry, description, source;
};
constexpr Example catalog[] = {
    {"canvas2d", "sketch.js", "Pointer-controlled orbit with a speed parameter", canvasSource},
    {"shader", "sketch.js", "Animated SkSL RuntimeShader", shaderSource},
    {"spiral", "sketch.ts", "Interactive spiral with gradients and key events", sketchSource},
    {"koi", "sketch.ts", "Koi pond with steering, paths and clipping", koiSource},
    {"escher", "sketch.ts", "The Long Way Up: an impossible staircase with animated walkers and SkSL paper grain", escherSource}
};

inline const Example& lookup(std::string_view name) {
    for (auto& e : catalog) if (e.name == name) return e;
    throw std::runtime_error("Unknown example " + std::string(name));
}

inline void init(const std::filesystem::path& dir, const Example& example) {
    if (!std::filesystem::create_directory(dir))
        throw std::runtime_error("Choose a new project directory");
    auto write = [&](std::string_view name, std::string_view content) {
        std::ofstream out(dir / name, std::ios::binary);
        if (!(out << content).flush()) throw std::runtime_error("Cannot write " + std::string(name));
    };
    write(example.entry, example.source);
    write("mgfx.d.ts", mgfxTypes);
    const bool ts = example.entry.ends_with(".ts");
    write(ts ? "tsconfig.json" : "jsconfig.json", R"({
  "compilerOptions": {
    "target": "ES2022", "module": "ESNext", "lib": ["ES2022"], "types": [],
    "strict": true, "noEmit": true, "allowJs": true, "checkJs": true
  },
  "include": ["mgfx.d.ts", "sketch.*"]
}
)");
    std::cout << "Created " << dir << "\nFrom that directory run mgfx run " << example.entry << '\n';
    if (ts) std::cout << "TypeScript requires esbuild on PATH or MGFX_ESBUILD.\n";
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
        if ((args.size() != 1 && (args.size() != 3 || args[1] != "--template")) ||
            args.front().empty() || args.front().starts_with('-'))
            throw std::runtime_error("Expected mgfx init <new-directory> [--template name]");
        return init(args.front(), lookup(args.size() == 1 ? "canvas2d" : args[2]));
    }
    bool json = std::erase(args, "--json") != 0;
    if (json) enableJsonDiagnostics();
    if (args.size() > 1) throw std::runtime_error("Expected at most one name");
    if (command == "docs") return docs(args.empty() ? "" : args.front(), json);
    if (!args.empty()) {
        const auto& example = lookup(args.front());
        if (!json) std::cout << example.source;
        else std::cout << R"({"schemaVersion":1,"name":)" << jsonString(example.name)
                       << R"(,"entry":)" << jsonString(example.entry)
                       << R"(,"source":)" << jsonString(example.source) << "}\n";
        return;
    }
    if (json) std::cout << R"({"schemaVersion":1,"examples":[)";
    for (auto& e : catalog) {
        if (!json) std::cout << e.name << "  " << e.description << '\n';
        else {
            if (&e != catalog) std::cout << ',';
            std::cout << R"({"name":)" << jsonString(e.name) << R"(,"entry":)" << jsonString(e.entry)
                      << R"(,"description":)" << jsonString(e.description) << '}';
        }
    }
    if (json) std::cout << "]}\n";
}
}
