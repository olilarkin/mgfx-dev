# NanoVG WebGPU Backend - Technical Documentation

## Current Status (January 2026)

The NanoVG WebGPU backend (`nanovg_wgpu.h`) is partially working with some known issues.

### What Works
- Panel backgrounds render with correct dark gray color
- Text rendering works correctly
- Solid color fills work
- Gradient fills work (innerCol to outerCol interpolation)
- Image textures load and display
- Strokes render correctly
- Convex polygon fills work correctly

### What's Broken
- **Color wheel ring**: Shows chevron/arrow artifacts instead of smooth ring
- **Graph bezier fill**: Shows chevron artifacts instead of smooth filled area
- **Drop shadows**: May have subtle issues (hard to verify)

---

## Issue #1: Dawn Uniform Buffer Bug at Offset 96 (FIXED)

### Problem
Reading from uniform buffer **offset 96** with dynamic offsets fails on Dawn/WebGPU:
- RGB components read as 0 (black)
- Alpha component reads correctly
- Only affects reads at exactly offset 96 from the bind group's base offset
- Only manifests when using dynamic uniform buffer offsets (for draw call batching)

### Root Cause
Unknown Dawn/WebGPU bug. Possibly related to memory alignment handling with dynamic offsets.

### Solution Implemented
Added 16 bytes of sacrificial padding at offset 96 to push color data to working offsets:

```
Offset   Field           Size    Status
------   -----           ----    ------
0-47     scissorMat      48      OK
48-95    paintMat        48      OK
96-111   padding96       16      SACRIFICIAL (skips buggy offset)
112-127  innerCol        16      OK (was at buggy 96)
128-143  outerCol        16      OK (was at 112)
144+     other fields    ...     OK
```

### Files Modified
- `examples/nanovg/nanovg_wgpu.h`
  - C++ struct `WGPUNVGfragUniforms`: Added `float padding96[4]`
  - WGSL struct `FragUniforms`: Added `padding96: vec4f`
  - Shader code: Uses `fragUniforms.innerCol` and `fragUniforms.outerCol` directly

---

## Issue #2: Non-Convex Polygon Triangulation (UNFIXED)

### Problem
WebGPU does not support `TriangleFan` primitive topology. NanoVG's GL backend uses triangle fans for fills, relying on stencil buffer for non-convex shapes. Our WebGPU backend must convert triangle fans to triangle lists.

For **convex polygons**, simple fan-to-list conversion works:
```cpp
// Fan vertex 0 as center, emit triangles (0,1,2), (0,2,3), (0,3,4), ...
for (int j = 0; j < numTriangles; j++) {
    verts.push_back(path->fill[0]);
    verts.push_back(path->fill[j + 1]);
    verts.push_back(path->fill[j + 2]);
}
```

For **non-convex polygons** (like arc rings, bezier fills), this creates overlapping/inverted triangles that render incorrectly.

### Shapes Affected

1. **Color wheel ring segments** (from `nvgArc`)
   - Vertices arranged as: inner arc (start→end) + outer arc (end→start)
   - Forms a ring/annulus shape with a hole in the middle
   - Triangle fan from vertex 0 crosses through the hole

2. **Graph bezier fills** (from `drawGraph`)
   - Bezier curve on top + lines to bottom corners
   - Concave top edge causes winding issues with triangle fan

### Attempted Solutions (All Failed)

1. **Arc-specific triangulation**: Assumed vertices split into inner/outer halves
   - Failed: Heuristics couldn't reliably distinguish arc rings from other shapes

2. **Winding-based detection**: Check if triangle fan produces mixed CW/CCW triangles
   - Failed: Both arc rings and bezier fills have mixed winding

3. **Distance-based detection**: Check if paired vertices (i, n-1-i) have consistent spacing
   - Failed: Graph fills can also have similar patterns

4. **Ring closure detection**: Check if first/last vertices are close
   - Failed: Both shape types can have similar closure properties

### Proper Solutions (Not Implemented)

#### Option A: Stencil-Based Filling (Recommended)
The GL backend uses a two-pass stencil approach:
1. **Pass 1**: Render all triangles to stencil buffer using increment/decrement
2. **Pass 2**: Fill pixels where stencil is non-zero

This correctly handles all polygon types including self-intersecting paths.

**Implementation requirements:**
- Create depth/stencil texture
- Create stencil-only pipeline (writes stencil, not color)
- Create fill pipeline (reads stencil, writes color)
- Modify render pass to include stencil attachment

#### Option B: Ear Clipping Triangulation
Implement proper polygon triangulation algorithm:
- O(n²) ear clipping algorithm
- Or use library like `libtess2` or `poly2tri`

**Pros**: Works for any simple polygon
**Cons**: More complex, may not handle self-intersecting paths

#### Option C: Shape-Specific Heuristics (Current Attempt)
Continue refining detection heuristics to choose triangulation method per-shape.

**Pros**: Simpler implementation
**Cons**: Fragile, may never work reliably for all cases

---

## File Reference

### Main Implementation
`/Users/oli/Dev/MyGraphics/examples/nanovg/nanovg_wgpu.h`

Key sections:
- Lines 59-78: `WGPUNVGfragUniforms` struct (C++ side)
- Lines 182-200: `FragUniforms` struct (WGSL side)
- Lines 272-313: `fs_main` fragment shader
- Lines 319-354: `fs_aa` fragment shader (anti-aliased strokes)
- Lines 954-971: Fill triangulation code (the problematic area)

### Demo Application
`/Users/oli/Dev/MyGraphics/examples/nanovg/nanovg_demo.cpp`

### Original NanoVG Reference
`/Users/oli/Dev/MyGraphics/modules/nanovg/`
- `src/nanovg.c`: Core NanoVG implementation
- `example/demo.c`: Demo rendering code (drawColorwheel, drawGraph, etc.)

---

## Testing

```bash
# Build
cmake --build --preset release

# Run demo (interactive)
./build/release/nanovg_demo

# Capture screenshot
./build/release/nanovg_demo --screenshot /tmp/nanovg.jpg -q 80 --frames 120
```

### Visual Checklist
- [ ] Panel background is dark gray (not black) ✓ WORKS
- [ ] Text is readable ✓ WORKS
- [ ] Color wheel shows rainbow gradient ✓ WORKS (colors correct)
- [ ] Color wheel ring is smooth ✗ BROKEN (chevron artifacts)
- [ ] Triangle in color wheel is visible ✓ WORKS
- [ ] Graph at bottom shows smooth bezier fill ✗ BROKEN (chevron artifacts)
- [ ] Images load and display ✓ WORKS

---

## Future Work Priority

1. **High**: Implement stencil-based filling for non-convex shapes
2. **Medium**: Investigate the Dawn offset 96 bug and report upstream
3. **Low**: Consider ear-clipping as alternative to stencil approach
