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

The demo cycles through three kinetic sculptures. Press a number to select a
scene and stay there, or pass `--scene 1`, `--scene 2` or `--scene 3` to
choose where the automatic cycle starts.

| Scene | What to watch |
|---|---|
| 1 · Crown | A radial impulse breaks a stepped brick cylinder into a ring of standing tiles. |
| 2 · Twist | A sideways impulse shears seven towers of interlocking planks. |
| 3 · Spiral | Only the first tile gets a push. Contact carries the motion through 217 dominoes. |

Box3D advances at 60 Hz with four solver substeps. Headless and frame-limited
runs advance one tick per frame at normal speed. To capture Twist mid-collapse, run

```bash
./build/release/box3d_demo --scene 2 --headless --frames 224 --screenshot twist.png
```

`mgfx::box3d::bodyModelMatrix()` supplies the transforms for a single instanced
WebGPU draw into an `mgfx::Offscreen3DTexture` with 4× MSAA and depth testing.
The same draw includes the projected shadows and sparks. Skia composites
the texture and draws the controls.

### Modal impact audio

With `MGFX_ENABLE_SFX=ON`, the demo synthesizes stereo audio at 48 kHz.
Press **3** to hear individual dominoes, then **2** to hear the longer
planks collide. Drag to orbit and listen for the stereo image to follow
the camera. Pass `--mute` to start silently.

The simulation selects up to two contacts per tick by approach speed and
reduced mass. Each contact excites both objects. The wood model uses four
free-beam bending modes in each transverse direction and three longitudinal
modes. The dimensions set the pitches, and the local strike point and normal
determine how strongly each mode rings. A harder hit produces a shorter
force pulse with more high-frequency energy. The stage has its own four
damped modes. The material constants approximate small wooden pieces.

`examples/box3d/modal_synth.h` contains the resonators and stereo reflections.
The SDL callback mixes up to 48 overlapping impacts without querying Box3D.
With `MGFX_BUILD_TESTS=ON`, build and run `box3d_modal_test` to check the
model and mixer without an audio device.

### Controls

| Input | Action |
|-------|--------|
| `1`, `2`, `3` | Select a scene and stop automatic cycling |
| `C` | Toggle automatic scene cycling |
| Drag (left mouse) | Orbit manually and stop automatic rotation |
| `O` | Toggle automatic rotation |
| Scroll | Zoom |
| Right-click or `B` | Trigger a pulse |
| `S` | Toggle quarter-speed playback |
| `Space` | Pause / resume simulation |
| `R` | Reset the scene |
| `D` | Drop a new box from above |
| `H` | Hide or show the overlay |
| `M` | Mute or unmute impact sounds when SFX is enabled |

The shortcuts along the bottom are also clickable. Click **Scene** to advance
to the next sculpture.

The renderer transforms box face normals by normalizing the scaled upper-left
3×3 of the model matrix — valid because box faces are axis-aligned before
rotation, so per-axis scaling never tilts them.
