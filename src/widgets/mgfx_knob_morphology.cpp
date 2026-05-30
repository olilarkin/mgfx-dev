#include "mgfx_knob_morphology.h"

#include <vector>

namespace mgfx {

static constexpr int kMaxLayersPerPreset = 4;

struct MorphologyLayerData {
    const char* svgPath;
    int role; // -1 = unused
};

struct MorphologyData {
    const char* name;
    int numLayers;
    MorphologyLayerData layers[kMaxLayersPerPreset];
    float innerRadiusRatio;
};

static const MorphologyData kPresetData[] = {
#include "mgfx_knob_morphology_data.inc"
};

static constexpr int kNumPresets = static_cast<int>(KnobMorphologyPreset::Count);

struct KnobMorphology::Impl {
    std::vector<MorphologyLayer> layers;
    float innerRadiusRatio = 0.75f;
    std::string name;
    bool valid = false;
};

KnobMorphology::KnobMorphology()
    : mImpl(std::make_unique<Impl>())
{
}

KnobMorphology::KnobMorphology(const char* svgPath, float innerRadiusRatio)
    : mImpl(std::make_unique<Impl>())
{
    if (svgPath && svgPath[0]) {
        MorphologyLayer layer;
        layer.path = Path2D(svgPath);
        layer.role = MorphologyLayerRole::Body;
        if (!layer.path.isEmpty()) {
            mImpl->layers.push_back(std::move(layer));
            mImpl->valid = true;
        }
    }
    mImpl->innerRadiusRatio = innerRadiusRatio;
}

KnobMorphology::~KnobMorphology() = default;

KnobMorphology::KnobMorphology(const KnobMorphology& other)
    : mImpl(std::make_unique<Impl>(*other.mImpl))
{
}

KnobMorphology& KnobMorphology::operator=(const KnobMorphology& other)
{
    if (this != &other) {
        *mImpl = *other.mImpl;
    }
    return *this;
}

KnobMorphology::KnobMorphology(KnobMorphology&& other) noexcept = default;
KnobMorphology& KnobMorphology::operator=(KnobMorphology&& other) noexcept = default;

bool KnobMorphology::isValid() const
{
    return mImpl->valid;
}

const Path2D& KnobMorphology::path() const
{
    static Path2D empty;
    if (!mImpl->layers.empty())
        return mImpl->layers[0].path;
    return empty;
}

float KnobMorphology::innerRadiusRatio() const
{
    return mImpl->innerRadiusRatio;
}

const std::string& KnobMorphology::name() const
{
    return mImpl->name;
}

void KnobMorphology::setName(const std::string& name)
{
    mImpl->name = name;
}

int KnobMorphology::numLayers() const
{
    return static_cast<int>(mImpl->layers.size());
}

const MorphologyLayer& KnobMorphology::layer(int index) const
{
    return mImpl->layers[index];
}

void KnobMorphology::addLayer(const char* svgPath, MorphologyLayerRole role)
{
    if (svgPath && svgPath[0]) {
        MorphologyLayer layer;
        layer.path = Path2D(svgPath);
        layer.role = role;
        if (!layer.path.isEmpty()) {
            mImpl->layers.push_back(std::move(layer));
            if (role == MorphologyLayerRole::Body)
                mImpl->valid = true;
        }
    }
}

void KnobMorphology::addLayer(Path2D path, MorphologyLayerRole role)
{
    if (!path.isEmpty()) {
        MorphologyLayer layer;
        layer.path = std::move(path);
        layer.role = role;
        mImpl->layers.push_back(std::move(layer));
        if (role == MorphologyLayerRole::Body)
            mImpl->valid = true;
    }
}

void KnobMorphology::setInnerRadiusRatio(float ratio)
{
    mImpl->innerRadiusRatio = ratio;
}

Path2D KnobMorphology::scaledPath(float radius) const
{
    if (mImpl->layers.empty())
        return {};
    Path2D result = mImpl->layers[0].path;
    TransformMatrix m;
    m.a = radius;
    m.d = radius;
    result.transform(m);
    return result;
}

Path2D KnobMorphology::scaledLayerPath(int layerIndex, float radius) const
{
    if (layerIndex < 0 || layerIndex >= static_cast<int>(mImpl->layers.size()))
        return {};
    Path2D result = mImpl->layers[layerIndex].path;
    TransformMatrix m;
    m.a = radius;
    m.d = radius;
    result.transform(m);
    return result;
}

static std::vector<KnobMorphology>& presetCache()
{
    static std::vector<KnobMorphology> cache;
    if (cache.empty()) {
        cache.reserve(kNumPresets);
        for (int i = 0; i < kNumPresets; ++i) {
            const auto& data = kPresetData[i];
            KnobMorphology morph;
            for (int j = 0; j < data.numLayers; ++j) {
                const auto& ld = data.layers[j];
                if (ld.role >= 0 && ld.svgPath && ld.svgPath[0]) {
                    if (j == 0) {
                        morph = KnobMorphology(ld.svgPath, data.innerRadiusRatio);
                    } else {
                        morph.addLayer(ld.svgPath, static_cast<MorphologyLayerRole>(ld.role));
                    }
                }
            }
            morph.setName(data.name);
            cache.push_back(std::move(morph));
        }
    }
    return cache;
}

const KnobMorphology& KnobMorphology::preset(KnobMorphologyPreset p)
{
    return preset(static_cast<int>(p));
}

const KnobMorphology& KnobMorphology::preset(int index)
{
    auto& cache = presetCache();
    if (index >= 0 && index < static_cast<int>(cache.size())) {
        return cache[index];
    }
    static KnobMorphology empty;
    return empty;
}

const KnobMorphology& KnobMorphology::preset(std::string_view name)
{
    auto& cache = presetCache();
    for (int i = 0; i < kNumPresets; ++i) {
        if (kPresetData[i].name == name) {
            return cache[i];
        }
    }
    static KnobMorphology empty;
    return empty;
}

int KnobMorphology::numPresets()
{
    return kNumPresets;
}

const char* KnobMorphology::presetName(int index)
{
    if (index >= 0 && index < kNumPresets) {
        return kPresetData[index].name;
    }
    return "";
}

const KnobMorphology& knobMorphology(KnobMorphologyPreset preset)
{
    return KnobMorphology::preset(preset);
}

} // namespace mgfx
