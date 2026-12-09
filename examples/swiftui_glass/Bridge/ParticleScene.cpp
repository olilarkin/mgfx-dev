#include "ParticleScene.h"
#include "particle_shapes.h"
ParticleScene::ParticleScene(mgfx::Context& context) : renderer_(std::make_unique<ParticleShapes>(context)) {
    // Native host composites bloom directly into its WebGPU pass.
    renderer_->setPostProcessingEnabled(false);
}
ParticleScene::~ParticleScene() = default;
void ParticleScene::settings(int shape, float morph, float size, float falloff, float threshold, float intensity, int blur, bool reset) {
    renderer_->selectShape(shape);
    renderer_->lerpSpeed_ = morph;
    renderer_->particleSize_ = size;
    renderer_->alphaFalloff_ = falloff;
    renderer_->setBloom(threshold, intensity, blur);
    if (reset) renderer_->resetCamera();
}
void ParticleScene::update(float dt, bool paused) {
    renderer_->onUpdate(paused ? 0.f : dt, !paused);
}
void ParticleScene::render(WGPURenderPassEncoder pass) { renderer_->onRender(pass); }
void ParticleScene::look(float x, float y) { renderer_->look(x, y); }
void ParticleScene::zoom(float amount) { renderer_->zoom(amount); }

std::string ParticleScene::apply(int kind, const std::string& source) {
    if (kind == 1) return renderer_->setTextShape(source);
    if (kind == 2) return renderer_->setSVGShape(source);
    return renderer_->evaluateShapeCode(source);
}

void ParticleScene::restoreShape(int shape) { renderer_->selectShape(shape, true); }
