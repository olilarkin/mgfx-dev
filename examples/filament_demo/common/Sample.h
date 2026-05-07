#pragma once

// Shared interface for each Filament SDK sample ported into the unified
// `filament_demo` executable. Each sample lives in
// `examples/filament_demo/samples/<name>.cpp` and exposes a single
//
//     SampleRegistration register_<name>_sample();
//
// returning a registration record. main.mm collects them all, lets each
// register CLI flags, parses, then constructs+runs the one selected via
// `--example <name>` (or the first by default).

#ifdef __APPLE__

#include "MgfxFilamentApp.h"

#include "example_app.h"

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/View.h>

#include <functional>
#include <memory>

namespace mgfx::filament_demo {

struct Sample {
    // Per-sample wrapper config — IBL path, orbit camera on/off, window
    // title, perspective FOV. Patched in to the FilamentApp Config before
    // run().
    Config configOverrides;

    // Filament lifecycle hooks. setup() runs after Engine + Scene + View are
    // up and IBL (if configured) is loaded; cleanup() runs before teardown.
    std::function<void(filament::Engine*, filament::View*, filament::Scene*)> setup;
    std::function<void(filament::Engine*, filament::View*, filament::Scene*)> cleanup;

    // Per-frame, fired before render. Same signature as upstream
    // FilamentApp::AnimCallback. Optional.
    std::function<void(filament::Engine*, filament::View*, double now)> animate;

    // ImGui hook for sample-specific controls. Renders inside the shared
    // panel after the framework controls. Optional.
    std::function<void(filament::Engine*, filament::View*)> imgui;
};

struct SampleRegistration {
    const char* name = "";
    const char* description = "";

    // Called once BEFORE ArgParser::parse() so the sample can register its
    // own CLI flags. Pointers passed to addString/addFlag must remain valid
    // for the lifetime of create().
    std::function<void(mgfx::ArgParser& parser)> registerArgs;

    // Called once AFTER parse() iff this sample was selected. Returns the
    // configured Sample (or nullptr on error).
    std::function<std::unique_ptr<Sample>()> create;
};

}  // namespace mgfx::filament_demo

#endif  // __APPLE__
