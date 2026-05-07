#pragma once

#include "mgfx_canvas.h"

#include <memory>
#include <string>
#include <string_view>

namespace mgfx {

// clang-format off
enum class KnobMorphologyPreset {
#include "mgfx_knob_morphology_enum.inc"
};
// clang-format on

class MGFX_API KnobMorphology {
public:
    KnobMorphology();
    KnobMorphology(const char* svgPath, float innerRadiusRatio = 0.75f);
    ~KnobMorphology();

    KnobMorphology(const KnobMorphology& other);
    KnobMorphology& operator=(const KnobMorphology& other);
    KnobMorphology(KnobMorphology&& other) noexcept;
    KnobMorphology& operator=(KnobMorphology&& other) noexcept;

    bool isValid() const;
    const Path2D& path() const;
    float innerRadiusRatio() const;
    const std::string& name() const;
    void setName(const std::string& name);

    Path2D scaledPath(float radius) const;

    static const KnobMorphology& preset(KnobMorphologyPreset p);
    static const KnobMorphology& preset(int index);
    static const KnobMorphology& preset(std::string_view name);
    static int numPresets();
    static const char* presetName(int index);

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};

MGFX_API const KnobMorphology& knobMorphology(KnobMorphologyPreset preset);

} // namespace mgfx
