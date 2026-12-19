#pragma once

#include "mgfx_controls_morphology.h"
#include "mgfx_knob_procedural.h"

namespace mgfx {

// A portable description of a knob. Presets are initial values, so the
// individual material parameters remain editable after choosing one.
struct MGFX_API KnobDesign {
    static constexpr int materialCount = 12;
    static constexpr size_t layerCount = static_cast<size_t>(MorphologyLayerRole::Count);
    struct Surface {
        int preset = 0;  // 0 = flat body, paint for details, inherit for other layers
        KnobMaterial material;
        bool operator==(const Surface&) const = default;
    };
    std::array<Surface, layerCount> surfaces{};
    int morphology = -1;
    ProceduralKnobParams procedural;
    int target = 43;
    float blend = 0;
    float bodyScale = .88f, trackRadius = .96f, trackWidth = 1.6f;
    bool showArc = false, showDetail = true, showIndicator = false, showFocus = true;
    uint32_t bodyColor = 0xff34383e, detailColor = 0xffffaa52;
    uint32_t trackColor = 0xff888888, accentColor = 0xffe68439;

    KnobDesign();
    bool operator==(const KnobDesign&) const = default;
    static const char* materialName(int index);
    void setPreset(MorphologyLayerRole role, int index);
    KnobMorphology geometry() const;
    void apply(MorphologyKnob& knob, bool rebuildGeometry = true) const;
    std::string toJSON() const;
    static Result<KnobDesign> fromJSON(std::string_view json);
    void randomize(uint32_t seed, bool shape = true, bool finishes = true, bool lighting = true);
};

}  // namespace mgfx
