#include "mgfx_knob_design.h"

#include <algorithm>
#include <choc/text/choc_JSON.h>
#include <cmath>
#include <random>
#include <stdexcept>
#include <type_traits>

namespace mgfx {
namespace {
using Role = MorphologyLayerRole;
using Material = KnobMaterial;
struct Preset {
    const char* name;
    Material (*make)();
};
constexpr Preset presets[] = {{"Flat", nullptr},
                              {"Dark plastic", Material::DarkPlastic},
                              {"Brushed aluminium", Material::BrushedMetal},
                              {"Chrome", Material::Chrome},
                              {"Soft rubber", Material::SoftRubber},
                              {"Anodized", Material::BlackAnodized},
                              {"Cream", Material::Cream},
                              {"Bakelite", Material::Bakelite},
                              {"Acrylic", Material::Acrylic},
                              {"Diamond knurl", Material::Knurled},
                              {"Concentric grooves", Material::Grooved},
                              {"Illuminated", Material::Illuminated}};
static_assert(std::size(presets) == KnobDesign::materialCount);
constexpr const char* keys[] = {"body", "detail", "skirt", "grip", "cap"};
static_assert(std::size(keys) == KnobDesign::layerCount);

// Walk one schema for both directions. Missing fields take defaults, but
// reject invalid types and ranges before constructing any paths or shaders.
struct Fields {
    choc::value::Value output = choc::value::createObject({});
    choc::value::ValueView input;
    bool reading = false;

    Fields() = default;
    explicit Fields(choc::value::ValueView v) : input(v), reading(true) {
        if (!input.isObject())
            throw std::invalid_argument("Expected a JSON object");
    }
    template<class T>
    void field(const char* key, T& value, double low = 0, double high = 1) {
        if (!reading) {
            if constexpr (std::is_same_v<T, bool>)
                output.addMember(key, value);
            else if constexpr (std::is_floating_point_v<T>)
                output.addMember(key, double(value));
            else
                output.addMember(key, static_cast<int64_t>(value));
            return;
        }
        if (!input.hasObjectMember(key))
            return;
        auto v = input[key];
        if constexpr (std::is_same_v<T, bool>) {
            if (!v.isBool())
                throw std::invalid_argument(key);
            value = v.getBool();
        } else {
            if (!v.isFloat() && !v.isInt())
                throw std::invalid_argument(key);
            double n = v.get<double>();
            if (!std::isfinite(n) || n < low || n > high ||
                (!std::is_floating_point_v<T> && n != std::floor(n)))
                throw std::invalid_argument(key);
            value = static_cast<T>(n);
        }
    }

    template<class Fn>
    void group(const char* key, Fn fn) {
        if (reading) {
            if (input.hasObjectMember(key)) {
                Fields child(input[key]);
                fn(child);
            }
        } else {
            Fields child;
            fn(child);
            output.addMember(key, child.output);
        }
    }
};

void visit(Fields& root, KnobDesign& d) {
    int version = 1;
    root.field("version", version, 1, 1);
    root.field("morphology", d.morphology, -1, KnobMorphology::numPresets() - 1);
    root.field("target", d.target, 0, KnobMorphology::numPresets() - 1);
    root.field("blend", d.blend);
    root.field("bodyScale", d.bodyScale, .2f, 1);
    root.field("trackRadius", d.trackRadius);
    root.field("trackWidth", d.trackWidth, .1f, 10);
    root.field("showArc", d.showArc);
    root.field("showDetail", d.showDetail);
    root.field("showIndicator", d.showIndicator);
    root.field("showFocus", d.showFocus);
    root.field("bodyColor", d.bodyColor, 0, UINT32_MAX);
    root.field("detailColor", d.detailColor, 0, UINT32_MAX);
    root.field("trackColor", d.trackColor, 0, UINT32_MAX);
    root.field("accentColor", d.accentColor, 0, UINT32_MAX);
    root.group("procedural", [&](Fields& f) {
        auto& p = d.procedural;
        f.field("shape", p.shape, 0, 2);
        f.field("numTeeth", p.numTeeth, 0, 128);
        f.field("toothDepth", p.toothDepth, 0, .75f);
        f.field("toothDuty", p.toothDuty, .02f, .98f);
        f.field("toothShape", p.toothShape, 0, 4);
        f.field("pointer", p.pointer, 0, 4);
        f.field("pointerSize", p.pointerSize, .01f, 1);
        f.field("pointerWidth", p.pointerWidth, .005f, .5f);
        f.field("pointerInset", p.pointerInset, 0, .75f);
        f.field("cornerRadius", p.cornerRadius, 0, .3f);
        f.field("edgeRounding", p.edgeRounding, 0, .3f);
        f.field("hasSkirt", p.hasSkirt);
        f.field("skirtWidth", p.skirtWidth, 0, .5f);
        f.field("innerRadiusRatio", p.innerRadiusRatio);
        f.field("capRadius", p.capRadius);
        f.field("gripWidth", p.gripWidth);
    });
    for (size_t i = 0; i < d.surfaces.size(); ++i) {
        root.group(keys[i], [&](Fields& f) {
            auto& surface = d.surfaces[i];
            f.field("preset", surface.preset, 0, KnobDesign::materialCount - 1);
            if (f.reading)
                d.setPreset(static_cast<Role>(i), surface.preset);
            auto& m = surface.material;
            f.field("baseColor", m.baseColor, 0, UINT32_MAX);
            f.field("specularColor", m.specularColor, 0, UINT32_MAX);
            f.field("finish", m.finish, 0, 8);
            f.field("metallic", m.metallic);
            f.field("roughness", m.roughness);
            f.field("bevelSize", m.bevelSize, 0, .4f);
            f.field("bevelDepth", m.bevelDepth, 0, 4);
            f.field("bevelProfile", m.bevelProfile, -1, 1);
            f.field("bevelTechnique", m.bevelTechnique, 0, 2);
            f.field("domeHeight", m.domeHeight, 0, 2);
            f.field("capSize", m.capSize);
            f.field("lightAngle", m.lightAngle, -180, 180);
            f.field("lightElevation", m.lightElevation, 0, 90);
            f.field("ambientStrength", m.ambientStrength);
            f.field("noiseAmount", m.noiseAmount);
            f.field("rimLight", m.rimLight);
            f.field("shadowOpacity", m.shadowOpacity);
            f.field("shadowBlur", m.shadowBlur, 0, 30);
            f.field("shadowDistance", m.shadowDistance, 0, 25);
            f.field("relief", m.relief, -2, 2);
            f.field("grooves", m.grooves, 1, 128);
        });
    }
}
}  // namespace

KnobDesign::KnobDesign() {
    setPreset(Role::Body, 1);
}

const char* KnobDesign::materialName(int index) {
    return index >= 0 && index < materialCount ? presets[index].name : "";
}

void KnobDesign::setPreset(Role role, int index) {
    if (index < 0 || index >= materialCount)
        return;
    surfaces.at(static_cast<size_t>(role)) = {index, index ? presets[index].make() : Material{}};
}

KnobMorphology KnobDesign::geometry() const {
    auto m = morphology < 0 ? buildProceduralKnob(procedural) : KnobMorphology::preset(morphology);
    if (blend > 0)
        return morphKnobSilhouettes(m, KnobMorphology::preset(target), blend);
    return m;
}

void KnobDesign::apply(MorphologyKnob& k, bool rebuild) const {
    if (rebuild)
        k.setMorphology(geometry());
    for (size_t i = 0; i < surfaces.size(); ++i) {
        auto role = static_cast<Role>(i);
        if (surfaces[i].preset)
            k.setLayerMaterial(role, surfaces[i].material);
        else
            k.clearLayerMaterial(role);
    }
    k.setBodyScale(bodyScale);
    k.setBodyColor(bodyColor);
    k.setDetailColor(detailColor);
    k.setShowDetail(showDetail);
    k.setShowIndicator(showIndicator);
    k.setShowValueArc(showArc);
    k.setShowFocusRing(showFocus);
    k.setTrackRadius(trackRadius);
    k.style().knobTrackWidth = trackWidth;
    k.style().frameColor = trackColor;
    k.style().fgColor = accentColor;
    k.style().textColor = detailColor;
}

std::string KnobDesign::toJSON() const {
    auto copy = *this;
    Fields f;
    visit(f, copy);
    return choc::json::toString(f.output, true);
}

Result<KnobDesign> KnobDesign::fromJSON(std::string_view json) {
    if (json.size() > 65536)
        return {{}, "Knob preset exceeds 64 KiB"};
    try {
        // CHOC reads a zero-terminated UTF-8 string, including for substring views.
        auto root = choc::json::parse(std::string(json));
        Fields f(root);
        KnobDesign d;
        visit(f, d);
        return {d, {}};
    } catch (const std::exception& e) {
        return {{}, std::string("Invalid knob preset: ") + e.what()};
    } catch (...) {
        return {{}, "Invalid knob preset"};
    }
}

void KnobDesign::randomize(uint32_t seed, bool shape, bool finishes, bool lighting) {
    std::mt19937 rng(seed);
    auto pick = [&](int n) { return int(rng() % n); };
    if (shape) {
        morphology = -1;
        blend = 0;
        procedural = {};
        auto& p = procedural;
        p.numTeeth = 4 + 2 * pick(20);
        p.toothShape = static_cast<EdgeFeatureShape>(pick(5));
        p.toothDepth = .035f + pick(16) * .01f;
        p.pointer = static_cast<PointerStyle>(1 + pick(4));
        p.pointerSize = p.pointer == PointerStyle::Line ? .48f : .16f;
        p.pointerInset = .2f;
        p.hasSkirt = pick(2) != 0;
        p.capRadius = pick(2) ? .66f : 0;
        p.gripWidth = pick(2) ? .24f : 0;
    }
    auto& body = surfaces[0].material;
    if (finishes) {
        rng.seed(seed ^ 0xa56ef32u);
        auto old = body;
        setPreset(Role::Body, 1 + pick(10));
        setPreset(Role::Cap, 1 + pick(7));
        setPreset(Role::Skirt, 1 + pick(7));
        setPreset(Role::Grip, pick(2) ? 9 : 4);
        setPreset(Role::Detail, pick(2) ? 11 : 0);
        body.lightAngle = old.lightAngle;
        body.lightElevation = old.lightElevation;
        body.ambientStrength = old.ambientStrength;
        body.shadowBlur = old.shadowBlur;
        body.shadowOpacity = old.shadowOpacity;
        body.shadowDistance = old.shadowDistance;
    }
    if (lighting) {
        rng.seed(seed ^ 0xc62d85au);
        body.lightAngle = float(pick(360) - 180);
        body.lightElevation = float(25 + pick(45));
    }
}
}  // namespace mgfx
