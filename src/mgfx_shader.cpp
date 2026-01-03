#include "mgfx_shader.h"

#include "include/core/SkData.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkShader.h"
#include "include/core/SkColorFilter.h"
#include "include/core/SkBlender.h"
#include "include/effects/SkRuntimeEffect.h"

#include <cstring>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <variant>

namespace mgfx {

// UniformInfo implementation
size_t UniformInfo::sizeInBytes() const {
    size_t baseSize = 0;
    switch (type) {
        case UniformType::Float:    baseSize = sizeof(float); break;
        case UniformType::Float2:   baseSize = sizeof(float) * 2; break;
        case UniformType::Float3:   baseSize = sizeof(float) * 3; break;
        case UniformType::Float4:   baseSize = sizeof(float) * 4; break;
        case UniformType::Float2x2: baseSize = sizeof(float) * 4; break;
        case UniformType::Float3x3: baseSize = sizeof(float) * 9; break;
        case UniformType::Float4x4: baseSize = sizeof(float) * 16; break;
        case UniformType::Int:      baseSize = sizeof(int32_t); break;
        case UniformType::Int2:     baseSize = sizeof(int32_t) * 2; break;
        case UniformType::Int3:     baseSize = sizeof(int32_t) * 3; break;
        case UniformType::Int4:     baseSize = sizeof(int32_t) * 4; break;
    }
    return baseSize * (count > 0 ? count : 1);
}

// RuntimeShader implementation
struct RuntimeShader::Impl {
    sk_sp<SkRuntimeEffect> effect;
    std::vector<UniformInfo> uniforms;
    std::vector<ChildInfo> children;
};

namespace {

UniformType convertUniformType(SkRuntimeEffect::Uniform::Type type) {
    switch (type) {
        case SkRuntimeEffect::Uniform::Type::kFloat:    return UniformType::Float;
        case SkRuntimeEffect::Uniform::Type::kFloat2:   return UniformType::Float2;
        case SkRuntimeEffect::Uniform::Type::kFloat3:   return UniformType::Float3;
        case SkRuntimeEffect::Uniform::Type::kFloat4:   return UniformType::Float4;
        case SkRuntimeEffect::Uniform::Type::kFloat2x2: return UniformType::Float2x2;
        case SkRuntimeEffect::Uniform::Type::kFloat3x3: return UniformType::Float3x3;
        case SkRuntimeEffect::Uniform::Type::kFloat4x4: return UniformType::Float4x4;
        case SkRuntimeEffect::Uniform::Type::kInt:      return UniformType::Int;
        case SkRuntimeEffect::Uniform::Type::kInt2:     return UniformType::Int2;
        case SkRuntimeEffect::Uniform::Type::kInt3:     return UniformType::Int3;
        case SkRuntimeEffect::Uniform::Type::kInt4:     return UniformType::Int4;
    }
    return UniformType::Float;  // fallback
}

ChildType convertChildType(SkRuntimeEffect::ChildType type) {
    switch (type) {
        case SkRuntimeEffect::ChildType::kShader:      return ChildType::Shader;
        case SkRuntimeEffect::ChildType::kColorFilter: return ChildType::ColorFilter;
        case SkRuntimeEffect::ChildType::kBlender:     return ChildType::Blender;
    }
    return ChildType::Shader;  // fallback
}

}  // namespace

RuntimeShader::RuntimeShader() : impl_(std::make_unique<Impl>()) {}

RuntimeShader::~RuntimeShader() = default;

RuntimeShader::RuntimeShader(RuntimeShader&& other) noexcept = default;
RuntimeShader& RuntimeShader::operator=(RuntimeShader&& other) noexcept = default;

RuntimeShader::RuntimeShader(sk_sp<SkRuntimeEffect> effect)
    : impl_(std::make_unique<Impl>()) {
    impl_->effect = std::move(effect);

    // Cache uniform info
    if (impl_->effect) {
        for (const auto& u : impl_->effect->uniforms()) {
            UniformInfo info;
            info.name = std::string(u.name);
            info.type = convertUniformType(u.type);
            info.offset = u.offset;
            info.count = u.count;
            info.isColor = u.isColor();
            impl_->uniforms.push_back(std::move(info));
        }

        // Cache child info
        for (const auto& c : impl_->effect->children()) {
            ChildInfo info;
            info.name = std::string(c.name);
            info.type = convertChildType(c.type);
            info.index = c.index;
            impl_->children.push_back(std::move(info));
        }
    }
}

Result<RuntimeShader> RuntimeShader::MakeShader(const std::string& sksl) {
    auto result = SkRuntimeEffect::MakeForShader(SkString(sksl.c_str()));
    if (!result.effect) {
        return {std::nullopt, result.errorText.c_str()};
    }
    return {RuntimeShader(std::move(result.effect)), ""};
}

Result<RuntimeShader> RuntimeShader::MakeColorFilter(const std::string& sksl) {
    auto result = SkRuntimeEffect::MakeForColorFilter(SkString(sksl.c_str()));
    if (!result.effect) {
        return {std::nullopt, result.errorText.c_str()};
    }
    return {RuntimeShader(std::move(result.effect)), ""};
}

Result<RuntimeShader> RuntimeShader::MakeBlender(const std::string& sksl) {
    auto result = SkRuntimeEffect::MakeForBlender(SkString(sksl.c_str()));
    if (!result.effect) {
        return {std::nullopt, result.errorText.c_str()};
    }
    return {RuntimeShader(std::move(result.effect)), ""};
}

Result<std::string> RuntimeShader::LoadSource(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        return {std::nullopt, "Failed to open file: " + path};
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return {buffer.str(), ""};
}

Result<RuntimeShader> RuntimeShader::MakeShaderFromFile(const std::string& path) {
    auto source = LoadSource(path);
    if (!source.ok()) {
        return {std::nullopt, source.error};
    }
    return MakeShader(*source);
}

Result<RuntimeShader> RuntimeShader::MakeColorFilterFromFile(const std::string& path) {
    auto source = LoadSource(path);
    if (!source.ok()) {
        return {std::nullopt, source.error};
    }
    return MakeColorFilter(*source);
}

Result<RuntimeShader> RuntimeShader::MakeBlenderFromFile(const std::string& path) {
    auto source = LoadSource(path);
    if (!source.ok()) {
        return {std::nullopt, source.error};
    }
    return MakeBlender(*source);
}

bool RuntimeShader::isValid() const {
    return impl_ && impl_->effect != nullptr;
}

const std::string& RuntimeShader::source() const {
    static const std::string empty;
    if (!isValid()) return empty;
    // Note: SkRuntimeEffect::source() returns std::string
    // We need to return a reference, so we store it
    static thread_local std::string cached;
    cached = impl_->effect->source();
    return cached;
}

std::vector<UniformInfo> RuntimeShader::uniforms() const {
    if (!impl_) return {};
    return impl_->uniforms;
}

std::vector<ChildInfo> RuntimeShader::children() const {
    if (!impl_) return {};
    return impl_->children;
}

size_t RuntimeShader::uniformSize() const {
    if (!isValid()) return 0;
    return impl_->effect->uniformSize();
}

const UniformInfo* RuntimeShader::findUniform(std::string_view name) const {
    if (!impl_) return nullptr;
    for (const auto& u : impl_->uniforms) {
        if (u.name == name) return &u;
    }
    return nullptr;
}

const ChildInfo* RuntimeShader::findChild(std::string_view name) const {
    if (!impl_) return nullptr;
    for (const auto& c : impl_->children) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

sk_sp<SkShader> RuntimeShader::makeShader(const UniformData& uniforms) const {
    if (!isValid()) return nullptr;
    auto data = uniforms.build(*this);
    if (!data) return nullptr;
    return impl_->effect->makeShader(std::move(data), {});
}

sk_sp<SkShader> RuntimeShader::makeShader(
    const UniformData& uniforms,
    const std::unordered_map<std::string, sk_sp<SkShader>>& children) const {
    if (!isValid()) return nullptr;
    auto data = uniforms.build(*this);
    if (!data) return nullptr;

    // Build children array in correct order
    std::vector<SkRuntimeEffect::ChildPtr> childPtrs(impl_->children.size());
    for (const auto& [name, shader] : children) {
        const ChildInfo* info = findChild(name);
        if (info && info->index >= 0 && static_cast<size_t>(info->index) < childPtrs.size()) {
            childPtrs[info->index] = shader;
        }
    }

    return impl_->effect->makeShader(std::move(data), childPtrs);
}

sk_sp<SkColorFilter> RuntimeShader::makeColorFilter(const UniformData& uniforms) const {
    if (!isValid()) return nullptr;
    auto data = uniforms.build(*this);
    if (!data) return nullptr;
    return impl_->effect->makeColorFilter(std::move(data));
}

sk_sp<SkBlender> RuntimeShader::makeBlender(const UniformData& uniforms) const {
    if (!isValid()) return nullptr;
    auto data = uniforms.build(*this);
    if (!data) return nullptr;
    return impl_->effect->makeBlender(std::move(data));
}

SkRuntimeEffect* RuntimeShader::effect() const {
    return impl_ ? impl_->effect.get() : nullptr;
}

// UniformData implementation
struct UniformData::Impl {
    // Store uniform values by name
    struct Value {
        std::vector<uint8_t> data;
        UniformType type;
        int count = 1;
    };
    std::unordered_map<std::string, Value> values;
};

UniformData::UniformData() : impl_(std::make_unique<Impl>()) {}
UniformData::~UniformData() = default;

UniformData::UniformData(const UniformData& other)
    : impl_(std::make_unique<Impl>(*other.impl_)) {}

UniformData& UniformData::operator=(const UniformData& other) {
    if (this != &other) {
        impl_ = std::make_unique<Impl>(*other.impl_);
    }
    return *this;
}

UniformData::UniformData(UniformData&& other) noexcept = default;
UniformData& UniformData::operator=(UniformData&& other) noexcept = default;

UniformData& UniformData::set(std::string_view name, float value) {
    Impl::Value v;
    v.data.resize(sizeof(float));
    std::memcpy(v.data.data(), &value, sizeof(float));
    v.type = UniformType::Float;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::set(std::string_view name, int value) {
    Impl::Value v;
    v.data.resize(sizeof(int32_t));
    std::memcpy(v.data.data(), &value, sizeof(int32_t));
    v.type = UniformType::Int;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::set(std::string_view name, float x, float y) {
    Impl::Value v;
    v.data.resize(sizeof(float) * 2);
    float values[2] = {x, y};
    std::memcpy(v.data.data(), values, sizeof(values));
    v.type = UniformType::Float2;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::setInt(std::string_view name, int x, int y) {
    Impl::Value v;
    v.data.resize(sizeof(int32_t) * 2);
    int32_t values[2] = {x, y};
    std::memcpy(v.data.data(), values, sizeof(values));
    v.type = UniformType::Int2;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::set(std::string_view name, float x, float y, float z) {
    Impl::Value v;
    v.data.resize(sizeof(float) * 3);
    float values[3] = {x, y, z};
    std::memcpy(v.data.data(), values, sizeof(values));
    v.type = UniformType::Float3;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::setInt(std::string_view name, int x, int y, int z) {
    Impl::Value v;
    v.data.resize(sizeof(int32_t) * 3);
    int32_t values[3] = {x, y, z};
    std::memcpy(v.data.data(), values, sizeof(values));
    v.type = UniformType::Int3;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::set(std::string_view name, float x, float y, float z, float w) {
    Impl::Value v;
    v.data.resize(sizeof(float) * 4);
    float values[4] = {x, y, z, w};
    std::memcpy(v.data.data(), values, sizeof(values));
    v.type = UniformType::Float4;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::setInt(std::string_view name, int x, int y, int z, int w) {
    Impl::Value v;
    v.data.resize(sizeof(int32_t) * 4);
    int32_t values[4] = {x, y, z, w};
    std::memcpy(v.data.data(), values, sizeof(values));
    v.type = UniformType::Int4;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::setColor(std::string_view name, float r, float g, float b, float a) {
    // Colors are stored as float4 (RGBA)
    return set(name, r, g, b, a);
}

UniformData& UniformData::setMatrix(std::string_view name, const float* values, int rows, int cols) {
    Impl::Value v;
    size_t size = sizeof(float) * rows * cols;
    v.data.resize(size);
    std::memcpy(v.data.data(), values, size);

    if (rows == 2 && cols == 2) v.type = UniformType::Float2x2;
    else if (rows == 3 && cols == 3) v.type = UniformType::Float3x3;
    else if (rows == 4 && cols == 4) v.type = UniformType::Float4x4;
    else v.type = UniformType::Float;  // fallback for non-standard sizes

    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::setMatrix3x3(std::string_view name, const SkMatrix& matrix) {
    // SkMatrix stores in row-major order, but SkSL expects column-major
    // SkMatrix layout: [scaleX, skewX, transX, skewY, scaleY, transY, persp0, persp1, persp2]
    float values[9];
    values[0] = matrix.get(SkMatrix::kMScaleX);
    values[1] = matrix.get(SkMatrix::kMSkewY);
    values[2] = matrix.get(SkMatrix::kMPersp0);
    values[3] = matrix.get(SkMatrix::kMSkewX);
    values[4] = matrix.get(SkMatrix::kMScaleY);
    values[5] = matrix.get(SkMatrix::kMPersp1);
    values[6] = matrix.get(SkMatrix::kMTransX);
    values[7] = matrix.get(SkMatrix::kMTransY);
    values[8] = matrix.get(SkMatrix::kMPersp2);

    return setMatrix(name, values, 3, 3);
}

UniformData& UniformData::setFloatArray(std::string_view name, const float* values, int count) {
    Impl::Value v;
    v.data.resize(sizeof(float) * count);
    std::memcpy(v.data.data(), values, sizeof(float) * count);
    v.type = UniformType::Float;
    v.count = count;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

UniformData& UniformData::setIntArray(std::string_view name, const int* values, int count) {
    Impl::Value v;
    v.data.resize(sizeof(int32_t) * count);
    std::memcpy(v.data.data(), values, sizeof(int32_t) * count);
    v.type = UniformType::Int;
    v.count = count;
    impl_->values[std::string(name)] = std::move(v);
    return *this;
}

sk_sp<SkData> UniformData::build(const RuntimeShader& shader) const {
    if (!shader.isValid()) return nullptr;

    size_t totalSize = shader.uniformSize();
    if (totalSize == 0) {
        // No uniforms needed
        return SkData::MakeEmpty();
    }

    // Create uniform buffer
    auto data = SkData::MakeZeroInitialized(totalSize);
    uint8_t* buffer = static_cast<uint8_t*>(data->writable_data());

    // Copy each uniform value to its correct offset
    for (const auto& info : shader.uniforms()) {
        auto it = impl_->values.find(info.name);
        if (it != impl_->values.end()) {
            const auto& value = it->second;
            size_t copySize = std::min(value.data.size(), info.sizeInBytes());
            std::memcpy(buffer + info.offset, value.data.data(), copySize);
        }
        // Uniforms not set will remain zero-initialized
    }

    return data;
}

void UniformData::clear() {
    impl_->values.clear();
}

}  // namespace mgfx
