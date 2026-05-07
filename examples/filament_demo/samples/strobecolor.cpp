// strobecolor — port of Filament SDK's samples/strobecolor.cpp.
// Animates the skybox color through R/G/B sinusoids. No mesh, no material —
// just a bare Skybox driven from the per-frame animate() callback.

#include "../common/Sample.h"

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/View.h>

#include <cmath>
#include <memory>

using namespace filament;

namespace mgfx::filament_demo {

namespace {
struct State {
    Skybox* skybox = nullptr;
};
}  // namespace

SampleRegistration register_strobecolor_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "strobecolor";
    reg.description = "Animated skybox color (R/G/B sinusoids)";
    reg.registerArgs = [](mgfx::ArgParser&) {};

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · strobecolor";
        sample->configOverrides.iblPrefix = "";  // no IBL
        sample->configOverrides.useOrbitCamera = false;

        sample->setup = [state](Engine* engine, View* view, Scene* scene) {
            state->skybox = Skybox::Builder().color({0.0f, 0.25f, 0.5f, 1.0f}).build(*engine);
            scene->setSkybox(state->skybox);
            view->setPostProcessingEnabled(false);
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            engine->destroy(state->skybox);
        };

        sample->animate = [state](Engine*, View*, double now) {
            constexpr float SPEED = 4.0f;
            const float r = 0.5f + 0.5f * std::sin(SPEED * now);
            const float g = 0.5f + 0.5f * std::sin(SPEED * now + (float)(M_PI * 2.0 / 3.0));
            const float b = 0.5f + 0.5f * std::sin(SPEED * now + (float)(M_PI * 4.0 / 3.0));
            state->skybox->setColor({r, g, b, 1.0f});
        };

        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
