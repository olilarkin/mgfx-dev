#pragma once

#include "mgfx_knob_design.h"

#include <filesystem>

namespace studio {
namespace fs = std::filesystem;
using Design = mgfx::KnobDesign;
using Knob = mgfx::MorphologyKnob;
using Role = mgfx::MorphologyLayerRole;
using Morph = mgfx::KnobMorphology;

mgfx::Result<Design> load(const fs::path& path);
bool save(const fs::path& path, const std::string& data);
std::string svg(const Design& design);
std::string cpp(const Design& design);
bool filmstrip(const fs::path& path, const Design& design, int size, int frames, double value);
}  // namespace studio
