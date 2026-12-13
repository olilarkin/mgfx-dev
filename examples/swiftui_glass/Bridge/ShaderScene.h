#pragma once
#include <mgfx/mgfx_shader.h>

class SkCanvas;

struct ShaderParameter {
    mgfx::UniformInfo uniform;
    bool integer = false;
    bool automatic = false;
    int matrixDimension = 0;
    float minimum = 0, maximum = 1;
    std::vector<float> values;
};

// Transactional reload: compiler/binding errors leave the last good effect alive.
class ShaderScene {
public:
    std::string load(const std::string& source);
    const std::vector<ShaderParameter>& parameters() const { return parameters_; }
    bool setUniform(const std::string& name, const std::vector<float>& values);
    void render(SkCanvas* canvas, int width, int height, int pixelWidth, int pixelHeight,
                float time);
private:
    std::optional<mgfx::RuntimeShader> shader_;
    std::vector<ShaderParameter> parameters_;
};
