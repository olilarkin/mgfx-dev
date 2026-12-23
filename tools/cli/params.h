#pragma once
#include "../../src/js/mgfx_json.h"
#include <mgfx/mgfx_js.h>
#include <fstream>
#include <stdexcept>

namespace mgfx_cli {
struct Preset {
    std::string input, output;

    bool prepare(mgfx::JsContext& js) const {
        if (input.empty()) return true;
        std::ifstream in(input);
        if (!in) throw std::runtime_error("Cannot read preset " + input);
        std::string text(std::istreambuf_iterator<char>(in), {});
        return js.executeScript("_mgfxPreset(JSON.parse(" + mgfx::js_detail::jsonString(text) + "))");
    }
    bool check(mgfx::JsContext& js) const {
        return input.empty() || js.executeScript("_mgfxCheckPreset()");
    }
    bool save(mgfx::JsContext& js) const {
        if (output.empty()) return true;
        if (!output.ends_with(".json")) throw std::runtime_error("Expected --save-params path ending in .json");
        std::string values;
        if (!js.evaluateString("JSON.stringify(mgfx.params.values(), null, 2)", values)) return false;
        std::ofstream file(output);
        if (!(file << values << '\n').flush()) throw std::runtime_error("Cannot save preset " + output);
        return true;
    }
};
}
