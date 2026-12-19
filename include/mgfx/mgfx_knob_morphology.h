#pragma once

#include "mgfx_canvas.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mgfx {

// clang-format off
enum class KnobMorphologyPreset {
#include "mgfx_knob_morphology_enum.inc"
};
// clang-format on

enum class MorphologyLayerRole {
    Body = 0,
    Detail = 1,
    Skirt,
    Grip,
    Cap,
    Count
};

struct MorphologyLayer {
    Path2D path;
    MorphologyLayerRole role = MorphologyLayerRole::Body;
};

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

    int numLayers() const;
    const MorphologyLayer& layer(int index) const;
    void addLayer(const char* svgPath, MorphologyLayerRole role);
    void addLayer(Path2D path, MorphologyLayerRole role);

    void setInnerRadiusRatio(float ratio);

    Path2D scaledPath(float radius) const;
    Path2D scaledLayerPath(int layerIndex, float radius) const;

    static const KnobMorphology& preset(KnobMorphologyPreset p);
    static const KnobMorphology& preset(int index);
    static const KnobMorphology& preset(std::string_view name);
    static int numPresets();
    static const char* presetName(int index);

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};

// Blends solid outlines. At either endpoint the original layers are preserved.
MGFX_API KnobMorphology morphKnobSilhouettes(const KnobMorphology& a, const KnobMorphology& b, float mix);

MGFX_API const KnobMorphology& knobMorphology(KnobMorphologyPreset preset);

} // namespace mgfx
