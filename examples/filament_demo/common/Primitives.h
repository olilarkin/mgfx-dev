#pragma once

// Inline procedural mesh builders shared across Filament samples.
// Each helper returns CPU-side vertex+index arrays; the caller owns the
// VertexBuffer/IndexBuffer construction and BufferDescriptor lifetime.

#ifdef __APPLE__

#include <math/mat3.h>
#include <math/norm.h>
#include <math/quat.h>
#include <math/vec3.h>

#include <cmath>
#include <cstdint>
#include <vector>

namespace mgfx::filament_demo {

// Vertex layout used by buildSphere: position + a packed tangent frame
// (compatible with Filament's Lit shading, which derives the normal from
// VertexAttribute::TANGENTS).
struct LitVertex {
    filament::math::float3 position;
    filament::math::short4 tangents;
};

struct LitMesh {
    std::vector<LitVertex> vertices;
    std::vector<uint16_t> indices;
};

// UV sphere. `segments` = longitudinal divisions, `rings` = latitudinal.
// Tangent frame: tangent along +U (longitude direction), bitangent along +V
// (latitude direction), normal radial.
inline LitMesh buildSphere(float radius, int segments, int rings) {
    LitMesh out;
    out.vertices.reserve((rings + 1) * (segments + 1));
    for (int r = 0; r <= rings; ++r) {
        const float v = (float)r / rings;
        const float phi = v * (float)M_PI;
        const float sp = std::sin(phi);
        const float cp = std::cos(phi);
        for (int s = 0; s <= segments; ++s) {
            const float u = (float)s / segments;
            const float theta = u * 2.0f * (float)M_PI;
            const float st = std::sin(theta);
            const float ct = std::cos(theta);

            const filament::math::float3 n{ ct * sp, cp, st * sp };
            const filament::math::float3 t{ -st, 0.0f, ct };
            const filament::math::float3 b = cross(n, t);

            LitVertex vert;
            vert.position = n * radius;
            vert.tangents = filament::math::packSnorm16(
                filament::math::mat3f::packTangentFrame({ t, b, n }).xyzw);
            out.vertices.push_back(vert);
        }
    }
    out.indices.reserve(rings * segments * 6);
    const int stride = segments + 1;
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            const uint16_t i0 = (uint16_t)(r * stride + s);
            const uint16_t i1 = (uint16_t)(i0 + 1);
            const uint16_t i2 = (uint16_t)(i0 + stride);
            const uint16_t i3 = (uint16_t)(i2 + 1);
            out.indices.push_back(i0);
            out.indices.push_back(i2);
            out.indices.push_back(i1);
            out.indices.push_back(i1);
            out.indices.push_back(i2);
            out.indices.push_back(i3);
        }
    }
    return out;
}

// XZ ground plane centered at origin. Tangent frame oriented with normal
// pointing up (+Y). Useful as a shadow receiver.
inline LitMesh buildPlane(float halfSize) {
    LitMesh out;
    const filament::math::float3 n{ 0.0f, 1.0f, 0.0f };
    const filament::math::float3 t{ 1.0f, 0.0f, 0.0f };
    const filament::math::float3 b{ 0.0f, 0.0f, 1.0f };
    const filament::math::short4 tbn = filament::math::packSnorm16(
        filament::math::mat3f::packTangentFrame({ t, b, n }).xyzw);
    out.vertices = {
        {{-halfSize, 0.0f, -halfSize}, tbn},
        {{ halfSize, 0.0f, -halfSize}, tbn},
        {{ halfSize, 0.0f,  halfSize}, tbn},
        {{-halfSize, 0.0f,  halfSize}, tbn},
    };
    out.indices = { 0, 2, 1, 0, 3, 2 };
    return out;
}

}  // namespace mgfx::filament_demo

#endif  // __APPLE__
