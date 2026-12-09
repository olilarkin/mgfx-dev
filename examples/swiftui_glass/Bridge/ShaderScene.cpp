#include "ShaderScene.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"
#include <algorithm>
#include <cmath>
#include <regex>
#include <sstream>
#include <unordered_map>

namespace {
// Metadata is optional; the compiler's reflection is the authority on which
// uniforms exist and how they are laid out. Comments only supply UI ranges.
std::unordered_map<std::string, std::string> sliderAnnotations(const std::string& source) {
    std::unordered_map<std::string, std::string> result;
    const std::regex annotation(R"((?:^|\n)[ \t]*(?:layout\s*\([^)]*\)\s*)?uniform\s+\w+\s+(\w+)\s*(?:\[[^\]]+\])?\s*;\s*//\s*@slider\(([^)]*)\))");
    // Strip block comments first so commented-out declarations cannot add UI metadata.
    const auto text = std::regex_replace(source, std::regex(R"(/\*[\s\S]*?\*/)"), " ");
    for (auto it = std::sregex_iterator(text.begin(), text.end(), annotation); it != std::sregex_iterator(); ++it) {
        result[(*it)[1].str()] = (*it)[2].str();
    }
    return result;
}
}

std::string ShaderScene::load(const std::string& source) {
    auto result = mgfx::RuntimeShader::MakeShader(source);
    if (!result) return result.error;
    if (!result->children().empty()) return "Child effects are not bound by this demo.";
    const auto annotations = sliderAnnotations(source);
    std::vector<ShaderParameter> parameters;
    for (const auto& uniform : result->uniforms()) {
        ShaderParameter parameter;
        parameter.uniform = uniform;
        parameter.integer = uniform.type >= mgfx::UniformType::Int;
        parameter.automatic = uniform.name == "resolution" || uniform.name == "time";
        const auto expected = uniform.name == "resolution" ? mgfx::UniformType::Float2 : mgfx::UniformType::Float;
        if (parameter.automatic && (uniform.type != expected || uniform.count != 1)) {
            return "Uniform '" + uniform.name + "' must be " +
                   (uniform.name == "resolution" ? "float2." : "float.");
        }
        switch (uniform.type) {
            case mgfx::UniformType::Float2x2: parameter.matrixDimension = 2; break;
            case mgfx::UniformType::Float3x3: parameter.matrixDimension = 3; break;
            case mgfx::UniformType::Float4x4: parameter.matrixDimension = 4; break;
            default: break;
        }
        float initial = 0;
        parameter.maximum = parameter.integer ? 10.f : 1.f;
        if (auto annotation = annotations.find(uniform.name); annotation != annotations.end()) {
            auto text = annotation->second;
            std::replace(text.begin(), text.end(), ',', ' ');
            std::istringstream input(text);
            if (!(input >> parameter.minimum >> parameter.maximum >> initial) ||
                !std::isfinite(parameter.minimum) || !std::isfinite(parameter.maximum) || !std::isfinite(initial) ||
                parameter.minimum >= parameter.maximum || initial < parameter.minimum || initial > parameter.maximum ||
                (parameter.integer && (std::floor(parameter.minimum) != parameter.minimum ||
                                       std::floor(parameter.maximum) != parameter.maximum || std::floor(initial) != initial))) {
                return "Invalid @slider(min, max, default) for uniform '" + uniform.name + "'.";
            }
            input >> std::ws;
            if (!input.eof()) return "Unexpected text in @slider for uniform '" + uniform.name + "'.";
        }
        // Keep conversion to int32 representable even when annotation bounds are large.
        if (parameter.integer) {
            parameter.minimum = std::max(parameter.minimum, -2147483648.f);
            parameter.maximum = std::min(parameter.maximum, 2147483520.f);
            if (parameter.minimum >= parameter.maximum) return "Integer slider range is out of bounds for '" + uniform.name + "'.";
        }
        parameter.values.assign(uniform.sizeInBytes() / sizeof(float), std::clamp(initial, parameter.minimum, parameter.maximum));
        parameters.push_back(std::move(parameter));
    }
    shader_.emplace(std::move(*result));
    parameters_ = std::move(parameters);
    return {};
}

bool ShaderScene::setUniform(const std::string& name, const std::vector<float>& values) {
    for (auto& parameter : parameters_) {
        if (parameter.uniform.name != name || parameter.automatic || parameter.values.size() != values.size()) continue;
        if (std::any_of(values.begin(), values.end(), [](float value) { return !std::isfinite(value); })) return false;
        for (size_t i = 0; i < values.size(); ++i) {
            auto value = std::clamp(values[i], parameter.minimum, parameter.maximum);
            parameter.values[i] = parameter.integer ? std::round(value) : value;
        }
        return true;
    }
    return false;
}

void ShaderScene::render(SkCanvas* canvas, int width, int height, int pixelWidth, int pixelHeight,
                         float time) {
    canvas->clear(SK_ColorBLACK);
    if (!shader_) return;
    width = std::max(1, width);
    height = std::max(1, height);
    mgfx::UniformData uniforms;
    uniforms.set("resolution", float(width), float(height));
    uniforms.set("time", time);
    for (const auto& parameter : parameters_) {
        if (parameter.automatic) continue;
        if (parameter.integer) {
            std::vector<int> values(parameter.values.begin(), parameter.values.end());
            uniforms.setIntArray(parameter.uniform.name, values);
        } else {
            uniforms.setFloatArray(parameter.uniform.name, parameter.values);
        }
    }
    SkPaint paint;
    paint.setShader(shader_->makeShader(uniforms));
    canvas->save();
    canvas->scale(float(pixelWidth) / width, float(pixelHeight) / height);
    canvas->drawRect(SkRect::MakeWH(width, height), paint);
    canvas->restore();
}
