#pragma once

// mgfx <-> box3d integration helpers.
//
// Optional: only available when MGFX is built with -DMGFX_ENABLE_BOX3D=ON,
// which fetches Erin Catto's box3d rigid-body physics engine
// (https://github.com/erincatto/box3d) via CMake FetchContent and links the
// `box3d::box3d` target into consumers.
//
// This header is intentionally tiny and header-only: it converts box3d's C
// math types into glm and produces model matrices you can feed straight into a
// WebGPU renderer. It has no dependency on any mgfx runtime object, so it can
// be reused from any example or plugin that wants to visualise a box3d world.

#include <box3d/box3d.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace mgfx::box3d {

// Convert a box3d vector into a glm vector.
inline glm::vec3 toGlm(b3Vec3 v) { return glm::vec3(v.x, v.y, v.z); }

// Convert a box3d quaternion into a glm quaternion.
//
// box3d stores the quaternion as a vector part `v` (b3Vec3) plus a scalar part
// `s`, whereas glm::quat is constructed as (w, x, y, z).
inline glm::quat toGlm(b3Quat q) { return glm::quat(q.s, q.v.x, q.v.y, q.v.z); }

// Build a model matrix (translation * rotation * scale) for a body.
//
// `halfExtents` should match the half-sizes passed to b3MakeBoxHull() when the
// body's box shape was created, so that a unit cube (vertices in [-1, 1]) is
// scaled to the correct physical size before being placed in the world.
inline glm::mat4 bodyModelMatrix(b3BodyId body, const glm::vec3& halfExtents) {
    const auto p = b3Body_GetPosition(body);
    const auto r = b3Body_GetRotation(body);

    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, p.y, p.z));
    m *= glm::mat4_cast(toGlm(r));
    m = glm::scale(m, halfExtents);
    return m;
}

} // namespace mgfx::box3d
