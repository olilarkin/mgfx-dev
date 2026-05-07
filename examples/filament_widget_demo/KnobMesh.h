#pragma once

#ifdef __APPLE__

#include "../filament_demo/common/Primitives.h"

#include <cmath>

namespace mgfx::filament_widget {

struct ProfilePoint {
    float r;
    float y;
};

// Builds a knob mesh by revolving a 2D profile around Y.
//
// Features:
//   - Knurled grip: sinusoidal radial modulation on the skirt
//   - Pointer tab: a raised nub on the outer rim at angle 0 that sticks up
//     above the top surface, catching specular highlights as the knob rotates
//
// `segments` = divisions around the revolution axis.
// `knurlCount` = number of grip ridges (0 to disable).
// `knurlDepth` = radial amplitude of the knurling.
// `pointerWidth` = angular half-width of the pointer tab in radians.
// `pointerHeight` = how far the tab rises above the rim.
inline filament_demo::LitMesh buildKnobMesh(
        int segments = 96,
        int knurlCount = 32,
        float knurlDepth = 0.015f,
        float pointerWidth = 0.10f,
        float pointerHeight = 0.08f) {

    namespace fmath = filament::math;

    //  Profile (cross-section, center-bottom to center-top):
    //  0  center bottom (closes the mesh)
    //  1  bottom rim
    //  2  skirt bottom      (knurl zone)
    //  3  skirt top         (knurl zone)
    //  4  shoulder flare    (knurl zone)
    //  5  top bevel
    //  6  top surface edge  (pointer zone — rim)
    //  7  top surface mid
    //  8  center top
    const ProfilePoint profile[] = {
        {0.00f, -0.10f},   // 0  center bottom
        {0.78f, -0.10f},   // 1  bottom rim (flush with skirt)
        {0.80f, -0.08f},   // 2  skirt bottom
        {0.80f,  0.10f},   // 3  skirt top
        {0.82f,  0.13f},   // 4  shoulder flare
        {0.75f,  0.18f},   // 5  top bevel
        {0.65f,  0.22f},   // 6  top surface edge
        {0.30f,  0.22f},   // 7  top surface mid
        {0.00f,  0.22f},   // 8  center top
    };
    constexpr int profileCount = sizeof(profile) / sizeof(profile[0]);

    auto isKnurlZone = [](int pi) { return pi >= 2 && pi <= 4; };
    auto isPointerZone = [](int pi) { return pi >= 4 && pi <= 6; };

    filament_demo::LitMesh out;
    out.vertices.reserve(profileCount * (segments + 1));

    for (int s = 0; s <= segments; ++s) {
        const float u = (float)s / segments;
        const float theta = u * 2.0f * (float)M_PI;
        const float ct = std::cos(theta);
        const float st = std::sin(theta);

        float knurl = knurlCount > 0
            ? knurlDepth * std::cos((float)knurlCount * theta)
            : 0.0f;

        // Pointer tab: smooth bump near angle 0 (positive X).
        float angDist = theta;
        if (angDist > (float)M_PI) angDist -= 2.0f * (float)M_PI;
        angDist = std::fabs(angDist);
        float ptrFactor = 0.0f;
        if (angDist < pointerWidth) {
            float t = angDist / pointerWidth;
            // Smooth cosine bump — no hard edges.
            ptrFactor = 0.5f * (1.0f + std::cos(t * (float)M_PI));
        }

        for (int pi = 0; pi < profileCount; ++pi) {
            float r = profile[pi].r;
            float y = profile[pi].y;

            if (isKnurlZone(pi) && r > 0.01f) {
                r += knurl;
            }

            if (isPointerZone(pi) && ptrFactor > 0.0f) {
                y += pointerHeight * ptrFactor;
                r += pointerHeight * 0.25f * ptrFactor;
            }

            filament_demo::LitVertex vert;
            vert.position = { r * ct, y, r * st };

            float r0 = (pi > 0) ? profile[pi - 1].r : profile[pi].r;
            float y0 = (pi > 0) ? profile[pi - 1].y : profile[pi].y;
            float r1 = (pi < profileCount - 1) ? profile[pi + 1].r : profile[pi].r;
            float y1 = (pi < profileCount - 1) ? profile[pi + 1].y : profile[pi].y;

            if (pi > 0 && isKnurlZone(pi - 1) && r0 > 0.01f) r0 += knurl;
            if (pi < profileCount - 1 && isKnurlZone(pi + 1) && r1 > 0.01f) r1 += knurl;

            float dr = r1 - r0;
            float dy = y1 - y0;
            float len = std::sqrt(dr * dr + dy * dy);
            if (len < 1e-6f) len = 1.0f;

            float nr = dy / len;
            float ny = -dr / len;

            if (r < 0.01f) {
                nr = 0.0f;
                ny = (y >= 0.0f) ? 1.0f : -1.0f;
            }

            fmath::float3 normal = normalize(fmath::float3{ nr * ct, ny, nr * st });
            fmath::float3 tangent = fmath::float3{ -st, 0.0f, ct };
            fmath::float3 bitangent = cross(normal, tangent);

            vert.tangents = fmath::packSnorm16(
                fmath::mat3f::packTangentFrame({ tangent, bitangent, normal }).xyzw);
            out.vertices.push_back(vert);
        }
    }

    out.indices.reserve(profileCount * segments * 6);
    for (int s = 0; s < segments; ++s) {
        for (int pi = 0; pi < profileCount - 1; ++pi) {
            uint16_t i0 = (uint16_t)(s * profileCount + pi);
            uint16_t i1 = (uint16_t)(i0 + 1);
            uint16_t i2 = (uint16_t)(i0 + profileCount);
            uint16_t i3 = (uint16_t)(i2 + 1);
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

}  // namespace mgfx::filament_widget

#endif  // __APPLE__
