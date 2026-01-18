#pragma once

/**
 * @ingroup Graphics
 * @file mgfx_shader.h
 * @brief Runtime shader support via SkSL (Skia Shading Language)
 */

#include "mgfx_types.h"  // for MGFX_API

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Forward declarations for Skia types
class SkRuntimeEffect;
class SkShader;
class SkColorFilter;
class SkBlender;
class SkData;
class SkMatrix;
template <typename T> class sk_sp;

namespace mgfx {

// Forward declarations
class RuntimeShader;
class UniformData;

// Uniform type enumeration
enum class UniformType {
    Float,
    Float2,
    Float3,
    Float4,
    Float2x2,
    Float3x3,
    Float4x4,
    Int,
    Int2,
    Int3,
    Int4
};

// Child effect type enumeration
enum class ChildType {
    Shader,
    ColorFilter,
    Blender
};

// Uniform metadata
struct MGFX_API UniformInfo {
    std::string name;
    UniformType type;
    size_t offset;
    int count;  // >1 for arrays
    bool isColor;  // true if declared with layout(color)

    // Get size in bytes for this uniform
    constexpr size_t sizeInBytes() const {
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
        return baseSize * (count > 0 ? static_cast<size_t>(count) : 1);
    }
};

// Child effect metadata
struct MGFX_API ChildInfo {
    std::string name;
    ChildType type;
    int index;
};

// Result type for shader compilation
template <typename T>
struct Result {
    std::optional<T> value;
    std::string error;

    bool ok() const { return value.has_value(); }
    explicit operator bool() const { return ok(); }

    T& operator*() { return *value; }
    const T& operator*() const { return *value; }
    T* operator->() { return &*value; }
    const T* operator->() const { return &*value; }
};

// Wrapper around SkRuntimeEffect for easy shader management
// SkSL (Skia Shading Language) is compiled to native GPU code (WGSL/Metal/etc.)
class MGFX_API RuntimeShader {
public:
    // Compile SkSL source into different effect types
    // Shader entry point: vec4 main(vec2 fragCoord) - returns premultiplied color
    static Result<RuntimeShader> MakeShader(const std::string& sksl);

    // ColorFilter entry point: vec4 main(vec4 inColor)
    static Result<RuntimeShader> MakeColorFilter(const std::string& sksl);

    // Blender entry point: vec4 main(vec4 srcColor, vec4 dstColor)
    static Result<RuntimeShader> MakeBlender(const std::string& sksl);

    // Load and compile from file
    static Result<RuntimeShader> MakeShaderFromFile(const std::string& path);
    static Result<RuntimeShader> MakeColorFilterFromFile(const std::string& path);
    static Result<RuntimeShader> MakeBlenderFromFile(const std::string& path);

    // Load SkSL source from file (utility function)
    static Result<std::string> LoadSource(const std::string& path);

    // Create from pre-compiled effect (for ResourceManager integration)
    // Takes ownership of the effect.
    static RuntimeShader FromEffect(sk_sp<SkRuntimeEffect> effect);

    // Default constructor creates an invalid shader
    RuntimeShader();
    ~RuntimeShader();

    // Move-only
    RuntimeShader(RuntimeShader&& other) noexcept;
    RuntimeShader& operator=(RuntimeShader&& other) noexcept;
    RuntimeShader(const RuntimeShader&) = delete;
    RuntimeShader& operator=(const RuntimeShader&) = delete;

    // Check if shader is valid
    bool isValid() const;
    explicit operator bool() const { return isValid(); }

    // Get the original SkSL source code
    const std::string& source() const;

    // Query uniforms and children
    std::vector<UniformInfo> uniforms() const;
    std::vector<ChildInfo> children() const;

    // Total size needed for uniform data
    size_t uniformSize() const;

    // Find specific uniform/child by name
    const UniformInfo* findUniform(std::string_view name) const;
    const ChildInfo* findChild(std::string_view name) const;

    // Create shader instances with uniform values
    // For use with SkPaint::setShader()
    sk_sp<SkShader> makeShader(const UniformData& uniforms) const;
    sk_sp<SkShader> makeShader(const UniformData& uniforms,
                                const std::unordered_map<std::string, sk_sp<SkShader>>& children) const;

    // Create color filter instances
    // For use with SkPaint::setColorFilter()
    sk_sp<SkColorFilter> makeColorFilter(const UniformData& uniforms) const;

    // Create blender instances
    // For use with SkPaint::setBlender()
    sk_sp<SkBlender> makeBlender(const UniformData& uniforms) const;

    // Access underlying Skia effect (advanced usage)
    SkRuntimeEffect* effect() const;

private:
    friend class UniformData;
    RuntimeShader(sk_sp<SkRuntimeEffect> effect);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Builder for uniform data - provides type-safe uniform setting
class MGFX_API UniformData {
public:
    UniformData();
    ~UniformData();

    // Copy and move
    UniformData(const UniformData& other);
    UniformData& operator=(const UniformData& other);
    UniformData(UniformData&& other) noexcept;
    UniformData& operator=(UniformData&& other) noexcept;

    // Set scalar uniform
    UniformData& set(std::string_view name, float value);
    UniformData& set(std::string_view name, int value);

    // Set vector uniforms (2D)
    UniformData& set(std::string_view name, float x, float y);
    UniformData& setInt(std::string_view name, int x, int y);

    // Set vector uniforms (3D)
    UniformData& set(std::string_view name, float x, float y, float z);
    UniformData& setInt(std::string_view name, int x, int y, int z);

    // Set vector uniforms (4D)
    UniformData& set(std::string_view name, float x, float y, float z, float w);
    UniformData& setInt(std::string_view name, int x, int y, int z, int w);

    // Set color uniform (for layout(color) uniforms)
    // Values are in sRGB color space, 0-1 range
    UniformData& setColor(std::string_view name, float r, float g, float b, float a = 1.0f);

    // Set matrix uniforms
    UniformData& setMatrix(std::string_view name, std::span<const float> values, int rows, int cols);
    UniformData& setMatrix3x3(std::string_view name, const SkMatrix& matrix);

    // Set array uniforms
    UniformData& setFloatArray(std::string_view name, std::span<const float> values);
    UniformData& setIntArray(std::string_view name, std::span<const int> values);

    // Build the uniform data for a specific shader
    // Returns nullptr if uniforms don't match the shader
    sk_sp<SkData> build(const RuntimeShader& shader) const;

    // Clear all uniform values
    void clear();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgfx
