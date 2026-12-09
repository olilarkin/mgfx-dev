#include "SponzaScene.h"
#include "examples/deferred_rendering.h"

SponzaScene::SponzaScene(mgfx::Context& context, const std::string& path)
    : renderer_(std::make_unique<DeferredRenderingExample>(context, path)) {
    renderer_->onUpdate(0.f);
}
SponzaScene::~SponzaScene() = default;
bool SponzaScene::loaded() const { return renderer_->sceneLoaded(); }
float SponzaScene::timeOfDay() const { return renderer_->timeOfDay(); }
void SponzaScene::applySettings(const MGFXDeferredSettings& settings, bool resetCamera) {
    firstPerson_ = settings.firstPerson;
    renderer_->applySettings(settings);
    if (resetCamera) renderer_->resetCamera();
}
void SponzaScene::update(float dt) { renderer_->onUpdate(dt); }
void SponzaScene::render(WGPURenderPassEncoder pass) { renderer_->onRender(pass); }
void SponzaScene::look(float x, float y) {
    mgfx::Event event{};
    event.type = mgfx::Event::Type::MouseButtonDown;
    event.button.button = 1;
    renderer_->onEvent(event);
    event.type = mgfx::Event::Type::MouseMotion;
    event.motion.xrel = x;
    event.motion.yrel = y;
    renderer_->onEvent(event);
    event.type = mgfx::Event::Type::MouseButtonUp;
    event.button.button = 1;
    renderer_->onEvent(event);
}
void SponzaScene::zoom(float amount) {
    if (firstPerson_) return;
    mgfx::Event event{};
    event.type = mgfx::Event::Type::MouseWheel;
    event.wheel.y = amount;
    renderer_->onEvent(event);
}
void SponzaScene::move(int direction, bool pressed) {
    if (direction < 0 || direction > 5) return;
    const SDL_Keycode keys[] = {SDLK_W, SDLK_S, SDLK_A, SDLK_D, SDLK_SPACE, SDLK_LSHIFT};
    mgfx::Event event{};
    event.type = pressed ? mgfx::Event::Type::KeyDown : mgfx::Event::Type::KeyUp;
    event.key.keycode = keys[direction];
    renderer_->onEvent(event);
}
void SponzaScene::clearInput() { renderer_->clearCameraInput(); }
