# GLTF PBR Rendering

This document describes the current state of GLTF model loading and PBR (Physically Based Rendering) in the `wgpu_demo` GLTF Model example.

## Current Implementation

### GLTF Loading

The demo uses [cgltf](https://github.com/jkuhlmann/cgltf) for parsing GLTF/GLB files.

**Supported:**
- GLTF 2.0 and GLB binary format
- Mesh primitives with positions, normals, and texture coordinates
- Scene hierarchy traversal with world transforms applied as geometry is loaded
- Embedded DamagedHelmet textures or external JPEGs named `Default_albedo.jpg`, `Default_metalRoughness.jpg`, `Default_normal.jpg`, `Default_AO.jpg` and `Default_emissive.jpg`
- File open dialog for loading custom models
- Embedded fallback model (Box.glb)

**Limitations:**
- Meshes are flattened into a single vertex/index buffer
- Repeated mesh references expand into separate geometry for each node
- The texture loader skips arbitrary material image URIs and images embedded in GLB files
- Single material applied to entire model
- Only triangle primitives supported

### PBR Shader

The shader implements the metallic-roughness PBR workflow based on the [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#metallic-roughness-material).

**Texture Maps:**
| Map | Channel | Description |
|-----|---------|-------------|
| Albedo (Base Color) | RGB | Surface color in sRGB |
| Metallic-Roughness | B=metallic, G=roughness | Material properties |
| Normal | RGB | Tangent-space normal map |
| Occlusion | R | Ambient occlusion |
| Emissive | RGB | Self-illumination in sRGB |

**BRDF:**
- Cook-Torrance specular BRDF
- GGX/Trowbridge-Reitz normal distribution function (NDF)
- Smith geometry function with Schlick-GGX approximation
- Fresnel-Schlick approximation

**Normal Mapping:**
- TBN matrix computed from screen-space derivatives (dFdx/dFdy)
- Works without explicit tangent vectors from GLTF

**Color Space:**
- sRGB to linear conversion for albedo and emissive textures
- Linear to sRGB conversion for final output
- Uncharted 2 filmic tone mapping

### Image-Based Lighting (IBL)

IBL provides ambient lighting from an environment map using the split-sum approximation.

**Environment Resources:**
| Resource | Size | Format | Description |
|----------|------|--------|-------------|
| Environment Cubemap | 256×256 | RGBA16Float | HDR sky with 6 mip levels |
| Irradiance Cubemap | 32×32 | RGBA16Float | Diffuse irradiance (convolved) |
| BRDF LUT | 256×256 | RG16Float | Pre-integrated BRDF |

**Procedural Sky:**
- Gradient from blue zenith to light blue horizon
- Gray ground below horizon
- HDR sun with glow

**Diffuse IBL:**
- Sample irradiance cubemap with surface normal
- Multiplied by (1 - metallic) for energy conservation

**Specular IBL:**
- Sample environment cubemap with reflection vector
- Roughness-based mip level selection (0 = mirror, 5 = diffuse)
- BRDF LUT lookup for Fresnel and visibility terms
- Split-sum approximation: `prefilteredColor * (F * brdf.x + brdf.y)`

### Skybox

- Fullscreen triangle rendered at far plane (z = 0.9999)
- Samples environment cubemap
- Depth test LessEqual, no depth write
- Same tone mapping as PBR shader
- Toggle via ImGui checkbox

### Rendering Pipeline

- Offscreen MSAA render target (4x by default)
- Depth buffer (Depth24Plus)
- Resolve to non-MSAA texture
- Blit to screen

## Missing Features

### High Priority

**Animation**
- Skeletal animation with joint matrices
- Morph target (blend shape) animation
- Animation playback controls

**Multiple Materials**
- Per-primitive material assignment
- Material uniform buffer array or bindless textures

**Scene Graph**
- Retain the hierarchy for runtime transform changes
- Draw repeated meshes with GPU instancing

**HDR Environment Loading**
- Load .hdr (Radiance) or .exr files
- Equirectangular to cubemap conversion

**Prefiltered Environment Map**
- Generate mip levels with proper GGX importance sampling
- Currently using base cubemap with roughness-based LOD (approximation)

### Medium Priority

**Alpha Modes**
- `OPAQUE` - current behavior
- `MASK` - alpha cutoff with discard
- `BLEND` - alpha blending with depth sorting

**Double-Sided Rendering**
- Material `doubleSided` property
- Disable backface culling per-material

**Tangent Vectors**
- Use TANGENT attribute from GLTF when available
- MikkTSpace generation for models without tangents

**Multiple Lights**
- Point, directional, spot light arrays
- Light uniform buffer

**Shadow Mapping**
- Depth-only shadow pass
- PCF or VSM filtering
- Cascaded shadow maps for directional lights

**Exposure Control**
- Manual exposure adjustment
- Auto-exposure based on scene luminance

### Nice to Have

**Post-Processing**
- Bloom for emissive and bright specular
- Screen-space ambient occlusion (SSAO)
- Screen-space reflections (SSR)

**GLTF Extensions**
- `KHR_materials_clearcoat` - clear coat layer
- `KHR_materials_transmission` - glass/liquids
- `KHR_materials_ior` - index of refraction
- `KHR_materials_volume` - subsurface scattering
- `KHR_materials_sheen` - fabric
- `KHR_materials_specular` - specular color/factor
- `KHR_materials_unlit` - unlit materials
- `KHR_lights_punctual` - point/spot/directional lights

**Texture Compression**
- KTX2 container format
- Basis Universal transcoding
- BCn/ASTC GPU compression

**Camera**
- Use cameras defined in GLTF file
- Perspective and orthographic projection

**Alternative Tone Mapping**
- ACES filmic
- AgX
- Khronos PBR Neutral

## References

- [glTF 2.0 Specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html)
- [Filament PBR Documentation](https://google.github.io/filament/Filament.html)
- [Learn OpenGL PBR](https://learnopengl.com/PBR/Theory)
- [Real Shading in Unreal Engine 4](https://blog.selfshadow.com/publications/s2013-shading-course/karis/s2013_pbs_epic_notes_v2.pdf)
- [Moving Frostbite to PBR](https://seblagarde.files.wordpress.com/2015/07/course_notes_moving_frostbite_to_pbr_v32.pdf)
