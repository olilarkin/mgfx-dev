#include "diagnostics.h"
#include "typescript.h"
#include "../src/js/mgfx_json.h"
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_log.h>

#include <charconv>
#include <filesystem>
#include <format>
#include <iostream>

namespace mgfx_cli {
using mgfx::js_detail::jsonString;

#ifdef MGFX_CLI_QUICKJS
constexpr bool staticImports = true;
#else
constexpr bool staticImports = false;
#endif

void printCapabilities(bool json) {
    const auto type = mgfx::JsContext::defaultEngineType();
    const char* engine = type == mgfx::JsEngineType::V8 ? "v8" :
                         type == mgfx::JsEngineType::JavaScriptCore ? "jsc" : "quickjs";
    // These describe the installed binary. No device discovery or permissions.
    const struct { const char* name; bool enabled; } features[] = {
        {"canvas2d", true}, {"webgpu", true}, {"webgl", MGFX_CLI_WEBGL},
        {"webAudio", MGFX_CLI_LABSOUND}, {"camera", MGFX_CLI_CAMERA},
        {"midi", MGFX_CLI_MIDI}, {"abletonLink", MGFX_CLI_LINK},
        {"svg", MGFX_CLI_SVG}, {"paragraph", MGFX_CLI_SKPARAGRAPH},
        {"sfx", MGFX_CLI_SFX}, {"videoPlayback", MGFX_CLI_VIDEO},
        {"webview", MGFX_CLI_WEBVIEW}, {"imgui", MGFX_CLI_IMGUI},
        {"animationExport", true},
#if defined(_WIN32) || defined(__APPLE__)
        {"screensaver", true},
#else
        {"screensaver", false},
#endif
        {"visualTests", true},
        {"typescriptTranspilation", true},
        {"parameters", true},
        {"stdioServer", true},
        {"discovery", true},
        {"deterministicRender", true}, {"inputReplay", true}, {"staticImports", staticImports}
    };

    if (json) {
        std::cout << R"({"schemaVersion":1,"version":")" MGFX_VERSION
                     R"(","engine":")" << engine << R"(","backends":["gpu","raster"],"features":{)";
        bool first = true;
        for (auto [name, enabled] : features) {
            if (!first) std::cout << ',';
            std::cout << jsonString(name) << ':' << (enabled ? "true" : "false");
            first = false;
        }
        std::cout << "}}\n";
    } else {
        std::cout << "mgfx " MGFX_VERSION " (" << engine << ")\nBackends: gpu, raster\n";
        for (auto [name, enabled] : features)
            std::cout << name << ": " << (enabled ? "yes" : "no") << '\n';
    }
}

namespace {
thread_local std::string recent;
}

// Retain just the latest error for stdio session inspection.
std::string_view lastDiagnostic() { return recent; }
void clearDiagnostic() { recent.clear(); }

namespace {

// QuickJS and V8 include locations in stack frames, sometimes in parentheses.
// Parse from the right so drive letters, spaces and colons in paths survive.
int takeNumber(std::string_view& text) {
    const auto colon = text.rfind(':');
    if (colon == text.npos) return 0;
    int number = 0;
    const auto end = text.data() + text.size();
    auto [ptr, error] = std::from_chars(text.data() + colon + 1, end, number);
    if (error != std::errc{} || ptr != end || number <= 0) return 0;
    text = text.substr(0, colon);
    return number;
}

void emit(std::string_view severity, std::string_view code, std::string_view message,
          std::string_view file = {}, int line = 0, int frame = 0, std::string_view stack = {}) {
    int column = 0;
    std::string source;
    if (!stack.empty()) {
        auto location = stack.substr(0, stack.find_first_of("\r\n"));
        if (location.starts_with("    at ")) {
            location.remove_prefix(7);
            if (auto start = location.find(" ("); start != location.npos && location.ends_with(')')) {
                location.remove_suffix(1);
                location.remove_prefix(start + 2);
            }
        } else if (auto at = location.find('@'); at != location.npos) {
            location.remove_prefix(at + 1); // JavaScriptCore: function@file:line:column
        }
        int last = takeNumber(location);
        if (last && !location.empty() && location.front() != '<') {
            line = takeNumber(location);
            if (line) column = last;
            else line = last;
            // The module loader gives the engine paths relative to the entry
            // directory. Retain the caller's path when reporting a location.
            source = code == "compile" && file.ends_with(".ts") ? std::string(location)
                : (std::filesystem::path(file).parent_path() / location).generic_string();
            mapLocation(source, line, column);
            file = source;
        }
    }

    if (!jsonDiagnostics()) {
        if (line) std::cerr << file << ":" << line << ":" << column << ": ";
        std::cerr << "[JS Error] " << message << '\n';
        if (!stack.empty()) std::cerr << stack << '\n';
        return;
    }
    auto record = std::format(R"({{"schemaVersion":1,"severity":{},"code":{},"message":{})",
                              jsonString(severity), jsonString(code), jsonString(message));
    if (!file.empty()) record += ",\"file\":" + jsonString(file);
    if (line) record += ",\"line\":" + std::to_string(line);
    if (column) record += ",\"column\":" + std::to_string(column);
    if (frame) record += ",\"frame\":" + std::to_string(frame);
    if (!stack.empty()) record += ",\"stack\":" + jsonString(stack);
    record += "}";
    if (severity == "error") recent = record;
    record += "\n";
    std::fwrite(record.data(), 1, record.size(), stderr);
    std::fflush(stderr);
}

} // namespace

void enableJsonDiagnostics() {
    mgfx::log::diagnosticSink = [](auto severity, auto code, auto message) {
        emit(severity, code, message);
    };
}

bool jsonDiagnostics() { return mgfx::log::diagnosticSink != nullptr; }

void report(std::string_view code, std::string_view message, std::string_view file,
            int line, int frame, std::string_view stack) {
    if (jsonDiagnostics()) emit("error", code, message, file, line, frame, stack);
    else std::cerr << "mgfx: " << message << '\n';
}

void scriptError(std::string_view message, std::string_view stack, std::string_view entry, int frame) {
    int line = 0;
    const bool jsc = mgfx::JsContext::defaultEngineType() == mgfx::JsEngineType::JavaScriptCore;
    const auto separator = message.find(": ");
    if (jsc && separator != message.npos) {
        // Syntax errors may have a filename:line prefix but no stack.
        auto prefix = message.substr(0, separator);
        if (auto number = takeNumber(prefix); number && prefix == std::filesystem::path(entry).filename().string()) {
            line = number;
            message.remove_prefix(separator + 2);
        }
    }
    if (stack.empty()) {
        auto start = message.find("\n    at ");
        if (start == message.npos && jsc) {
            // JSC appends one function@location per line.
            auto at = message.find('@', message.find('\n'));
            if (at != message.npos) start = message.rfind('\n', at);
        }
        if (start != message.npos) {
            stack = message.substr(start + 1);
            message = message.substr(0, start);
        }
    }
    emit("error", "javascript", message, entry, line, frame, stack);
}

} // namespace mgfx_cli
