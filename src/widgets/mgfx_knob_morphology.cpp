#include "mgfx_knob_morphology.h"

#include <vector>

namespace mgfx {

struct MorphologyData {
    const char* name;
    const char* svgPath;
    float innerRadiusRatio;
};

static const MorphologyData kPresetData[] = {
#include "mgfx_knob_morphology_data.inc"
};

static constexpr int kNumPresets = static_cast<int>(KnobMorphologyPreset::Count);

struct KnobMorphology::Impl {
    Path2D path;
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
        mImpl->path = Path2D(svgPath);
        mImpl->innerRadiusRatio = innerRadiusRatio;
        mImpl->valid = !mImpl->path.isEmpty();
    }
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
    return mImpl->path;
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

Path2D KnobMorphology::scaledPath(float radius) const
{
    Path2D result = mImpl->path;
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
            cache.emplace_back(data.svgPath, data.innerRadiusRatio);
            cache.back().setName(data.name);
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
