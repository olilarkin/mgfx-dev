# box3d Physics Integration

MGFX ships an **optional** integration with [box3d](https://github.com/erincatto/box3d),
Erin Catto's C rigid-body physics engine (the 3D successor to Box2D). When
enabled, MGFX fetches box3d via CMake `FetchContent`, exposes a tiny
glm-conversion helper header, and builds the `box3d_demo` example that
visualises a physics world with WebGPU.

## Enabling

box3d is **off by default** because it adds an extra dependency that has to be
fetched and compiled. Turn it on with:

```bash
cmake --preset release -DMGFX_ENABLE_BOX3D=ON
cmake --build --preset release
./build/release/box3d_demo
```

This does two things:

1. Fetches box3d (`GIT_TAG main`) and links the `box3d::box3d` target. box3d's
   own samples/tests/benchmarks/docs are disabled so only the library builds.
2. Builds the `box3d_demo` example (requires `SKIA_USE_GRAPHITE`).

box3d's headers are marked as *system* includes so their inline C math
functions don't trip MGFX's `-Wall -Wextra -pedantic` "warnings as errors"
policy.

## Integration helper: `mgfx_box3d.h`

`include/mgfx/mgfx_box3d.h` is a header-only bridge between box3d's C math types and glm.
It has no dependency on any MGFX runtime object, so it can be reused from any
example or plugin. When building MGFX from source with `MGFX_ENABLE_BOX3D=ON`,
linking `mgfx` supplies both `box3d::box3d` and `glm::glm` to your target.

```cmake
target_link_libraries(my_plugin PRIVATE mgfx)
```

The same option installs the helper as `include/mgfx/mgfx_box3d.h`. If you
use an installed library or XCFramework without the source-tree CMake target,
add the Box3D and GLM include paths and link the Box3D library yourself.

```cpp
#include <mgfx/mgfx_box3d.h>

// Convert box3d types to glm
glm::vec3 v = mgfx::box3d::toGlm(b3Body_GetPosition(body));
glm::quat q = mgfx::box3d::toGlm(b3Body_GetRotation(body));

// Build a model matrix for a body whose box shape has the given half-extents.
// Feed this straight into a WebGPU instance buffer.
glm::mat4 model = mgfx::box3d::bodyModelMatrix(body, glm::vec3(0.5f));
```

> box3d stores a quaternion as a vector part `v` (`b3Vec3`) plus a scalar part
> `s`, so `toGlm(b3Quat)` maps it to `glm::quat(q.s, q.v.x, q.v.y, q.v.z)`.

## The `box3d_demo` example

`examples/box3d/main.cpp` demonstrates the full pipeline:

1. **Simulate** — box3d steps a world containing a static ground slab and a
   tower of dynamic boxes that topples over (`b3World_Step` at 60 Hz, 4
   sub-steps).
2. **Extract** — each body's transform becomes a glm model matrix via
   `mgfx::box3d::bodyModelMatrix()`.
3. **Render** — every box is drawn in a *single instanced WebGPU draw call*
   with Lambert shading into an `mgfx::Offscreen3DTexture` (4× MSAA + depth).
4. **Composite** — Skia wraps the 3D texture as an `SkImage` and draws the HUD
   on top.

### Controls

| Input | Action |
|-------|--------|
| Drag (left mouse) | Orbit camera |
| Scroll | Zoom |
| `Space` | Pause / resume simulation |
| `R` | Reset the scene |
| `D` | Drop a new box from above |

The renderer transforms box face normals by normalizing the scaled upper-left
3×3 of the model matrix — valid because box faces are axis-aligned before
rotation, so per-axis scaling never tilts them.
