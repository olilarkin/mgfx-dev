// filament_demo — unified browser for Filament SDK ports running through the
// mgfx::filament_demo::FilamentApp wrapper. One binary, many samples,
// switched at startup with `--example <name>`.
//
// Each sample lives in `samples/<name>.cpp` and registers itself via the
// SampleRegistration shape (see common/Sample.h). main.mm:
//   1. Asks every sample to register its CLI flags
//   2. Parses argc/argv once (framework + sample flags share one parser)
//   3. Picks the requested sample, calls its create(), runs it
//
// Runtime sample switching is not currently supported — the wrapper's run()
// blocks until the window closes, and Engine teardown across samples needs
// careful ordering. The ImGui panel lists the registry so the user can see
// what's available; switching means relaunch with `--example <name>`.

#include "common/Sample.h"
#include "common/MgfxFilamentApp.h"

#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace mgfx::filament_demo {
// Registration factories — one per sample under samples/. Adding a new
// sample is two lines: declare here, and append to the vector below.
SampleRegistration register_gltf_viewer_sample();
SampleRegistration register_hellotriangle_sample();
SampleRegistration register_hellopbr_sample();
SampleRegistration register_strobecolor_sample();
SampleRegistration register_texturedquad_sample();
SampleRegistration register_point_sprites_sample();
SampleRegistration register_gltf_instances_sample();
SampleRegistration register_lightbulb_sample();
SampleRegistration register_suzanne_sample();
SampleRegistration register_heightfield_sample();
}

int main(int argc, char* argv[]) {
    using namespace mgfx::filament_demo;

    std::vector<SampleRegistration> registry;
    registry.push_back(register_gltf_viewer_sample());
    registry.push_back(register_hellopbr_sample());
    registry.push_back(register_hellotriangle_sample());
    registry.push_back(register_strobecolor_sample());
    registry.push_back(register_texturedquad_sample());
    registry.push_back(register_point_sprites_sample());
    registry.push_back(register_gltf_instances_sample());
    registry.push_back(register_lightbulb_sample());
    registry.push_back(register_suzanne_sample());
    registry.push_back(register_heightfield_sample());

    mgfx::ArgParser args("filament_demo",
        "Filament SDK samples ported onto MGFX's IOSurface bridge");
    std::string exampleName;
    args.addString("example", 'e',
        "Sample to run (gltf_viewer, hellopbr, hellotriangle, strobecolor, "
        "texturedquad, point_sprites, gltf_instances). Default: gltf_viewer.",
        &exampleName);

    // Let every sample register its own flags before we parse.
    for (auto& reg : registry) {
        if (reg.registerArgs) reg.registerArgs(args);
    }
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Resolve the picked sample.
    if (exampleName.empty()) exampleName = registry.front().name;
    SampleRegistration* picked = nullptr;
    for (auto& reg : registry) {
        if (std::strcmp(reg.name, exampleName.c_str()) == 0) {
            picked = &reg;
            break;
        }
    }
    if (!picked) {
        std::fprintf(stderr,
            "filament_demo: unknown --example '%s'. Available samples:\n",
            exampleName.c_str());
        for (auto& reg : registry) {
            std::fprintf(stderr, "  %-16s %s\n", reg.name, reg.description);
        }
        return 1;
    }

    auto sample = picked->create ? picked->create() : nullptr;
    if (!sample) {
        std::fprintf(stderr, "filament_demo: sample '%s' failed to create\n", picked->name);
        return 2;
    }

    // Patch the sample's overrides into a default Config, then forward
    // shared CLI options.
    Config cfg = sample->configOverrides;
    cfg.runOptions = args.toRunOptions();

    // Sample lifetime: each Sample's setup/cleanup/animate/imgui closures
    // capture a shared_ptr to per-sample state, so the std::function copies
    // we hand to FilamentApp keep that state alive on their own. We don't
    // need to retain the Sample objects themselves — they're consumed once
    // their callbacks are pulled out.
    SampleRegistration* currentReg = picked;
    Sample* currentSamplePtr = sample.get();
    // The first sample we hand to run() is the only one we need to keep
    // alive across the run() call body — runtime-switched samples are
    // owned by their own callback closures via shared_ptr capture, so this
    // single slot is enough.
    std::unique_ptr<Sample> liveSample = std::move(sample);

#ifdef MGFX_HAS_IMGUI
    // The shared ImGui closure is referenced from itself (so it can copy
    // itself into a SwitchRequest's imgui slot — otherwise the panel would
    // vanish after a switch). std::function lets us declare-then-assign so
    // the closure can capture a reference to it.
    std::function<void(filament::Engine*, filament::View*)> sharedImgui;
    sharedImgui = [&](filament::Engine* engine, filament::View* view) {
        ImGui::SetNextWindowSize(ImVec2(340, 0), ImGuiCond_FirstUseEver);
        ImGui::Begin("Filament");
        ImGui::Text("Sample: %s", currentReg->name);
        ImGui::TextWrapped("%s", currentReg->description);
        ImGui::Separator();
        ImGui::Text("FPS: %.1f (%.2f ms)",
                    ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
        ImGui::TextWrapped("Drag: rotate · Scroll: zoom");
        ImGui::Separator();
        if (ImGui::CollapsingHeader("Switch sample", ImGuiTreeNodeFlags_DefaultOpen)) {
            for (auto& reg : registry) {
                const bool isCurrent = (&reg == currentReg);
                ImGui::PushID(&reg);
                if (ImGui::Selectable(reg.name, isCurrent,
                                      isCurrent ? ImGuiSelectableFlags_Disabled : 0)) {
                    auto newSample = reg.create ? reg.create() : nullptr;
                    if (newSample) {
                        FilamentApp::SwitchRequest req;
                        req.config = newSample->configOverrides;
                        // runOptions are only meaningful for the outer ctx->run()
                        // loop — leave req.config.runOptions default for switches.
                        req.setup    = newSample->setup;
                        req.cleanup  = newSample->cleanup;
                        req.animate  = newSample->animate;
                        req.imgui    = sharedImgui;  // keep panel alive after switch
                        currentReg = &reg;
                        currentSamplePtr = newSample.get();
                        liveSample = std::move(newSample);
                        FilamentApp::get().requestSwitch(std::move(req));
                    } else {
                        std::fprintf(stderr,
                            "filament_demo: sample '%s' failed to create\n", reg.name);
                    }
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", reg.description);
                }
                ImGui::PopID();
            }
        }
        ImGui::Separator();
        if (currentSamplePtr && currentSamplePtr->imgui) {
            currentSamplePtr->imgui(engine, view);
        }
        ImGui::End();
    };
    FilamentApp::get().animate(currentSamplePtr->animate ? currentSamplePtr->animate : nullptr);
    FilamentApp::get().run(cfg,
        currentSamplePtr->setup ? currentSamplePtr->setup : [](auto*, auto*, auto*){},
        currentSamplePtr->cleanup ? currentSamplePtr->cleanup : [](auto*, auto*, auto*){},
        sharedImgui);
#else
    FilamentApp::get().animate(currentSamplePtr->animate ? currentSamplePtr->animate : nullptr);
    FilamentApp::get().run(cfg,
        currentSamplePtr->setup ? currentSamplePtr->setup : [](auto*, auto*, auto*){},
        currentSamplePtr->cleanup ? currentSamplePtr->cleanup : [](auto*, auto*, auto*){});
#endif
    return 0;
}
