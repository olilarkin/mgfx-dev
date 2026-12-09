#pragma once
#include <memory>
#include <string>
#include <webgpu/webgpu.h>
namespace mgfx { class Context; }
class ParticleShapes;
class ParticleScene {
public:
    explicit ParticleScene(mgfx::Context& context);
    ~ParticleScene();
    void restoreShape(int shape);
    void settings(int shape, float morph, float size, float falloff, float threshold, float intensity, int blur, bool reset);
    std::string apply(int kind, const std::string& source);
    void update(float dt, bool paused);
    void render(WGPURenderPassEncoder pass);
    void look(float x, float y);
    void zoom(float amount);
private:
    std::unique_ptr<ParticleShapes> renderer_;
};
