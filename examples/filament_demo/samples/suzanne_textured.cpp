// suzanne_textured — port of Filament SDK's samples/suzanne.cpp.
//
// Upstream uses filameshio + matc-baked materials + KTX2-compressed PBR
// textures. We substitute:
//   - filamesh → bundled suzanne.filamesh (baked once from monkey.obj via
//     `filamesh modules/filament/assets/models/monkey/monkey.obj <out>`)
//   - matc package → filamat compiling texturedLit at runtime
//   - KTX2 textures → the bundled PNG sources (color/normal/ao/metallic/
//     roughness) decoded via stb_image
//
// We deliberately use filameshio (not gltfio) because the normal map is
// authored against filamesh's tangent-space convention. gltfio computes
// its own tangents and the result is patchy.

#include "../common/Sample.h"

#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/TransformManager.h>
#include <filament/View.h>

#include <filamat/MaterialBuilder.h>

#include <filameshio/MeshReader.h>

#include <utils/EntityManager.h>

#include "stb_image.h"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

bool readFileToBuffer(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        std::fprintf(stderr, "suzanne_textured: failed to open %s\n", path.c_str());
        return false;
    }
    auto size = f.tellg();
    f.seekg(0);
    out.resize((size_t)size);
    f.read(reinterpret_cast<char*>(out.data()), size);
    return true;
}

filamat::Package compileTexturedLit(Engine* engine) {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("LitTextured")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::LIT)
        .require(VertexAttribute::UV0)
        .parameter("albedo", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .parameter("normal", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .parameter("roughness", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .parameter("metallic", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .parameter("ao", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .material(R"(
            void material(inout MaterialInputs material) {
                material.normal = texture(materialParams_normal, getUV0()).xyz * 2.0 - 1.0;
                prepareMaterial(material);
                material.baseColor = texture(materialParams_albedo, getUV0());
                material.roughness = texture(materialParams_roughness, getUV0()).r;
                material.metallic = texture(materialParams_metallic, getUV0()).r;
                material.ambientOcclusion = texture(materialParams_ao, getUV0()).r;
            }
        )")
        .build(engine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
    return pkg;
}

// Load a PNG via stb_image and create a Filament texture. `srgb` controls
// the internal format (color goes through sRGB, the rest are linear). All
// textures get a full mip chain — Suzanne is far enough from the camera
// that mipmaps matter for quality.
Texture* loadPngTexture(Engine* engine, const std::string& path, bool srgb, int forceChannels) {
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, forceChannels);
    if (!data) {
        std::fprintf(stderr, "suzanne_textured: failed to load %s\n", path.c_str());
        return nullptr;
    }
    Texture::Format pxFormat;
    Texture::InternalFormat internalFormat;
    switch (forceChannels) {
        case 1:
            pxFormat = Texture::Format::R;
            internalFormat = Texture::InternalFormat::R8;
            break;
        case 3:
            pxFormat = Texture::Format::RGB;
            internalFormat = srgb ? Texture::InternalFormat::SRGB8 : Texture::InternalFormat::RGB8;
            break;
        case 4:
        default:
            pxFormat = Texture::Format::RGBA;
            internalFormat = srgb ? Texture::InternalFormat::SRGB8_A8 : Texture::InternalFormat::RGBA8;
            forceChannels = 4;
            break;
    }
    // Texture::Usage doesn't expose operator| in this Filament build, so
    // OR via the underlying type and cast back.
    using UsageT = std::underlying_type_t<Texture::Usage>;
    const auto usage = static_cast<Texture::Usage>(
        static_cast<UsageT>(Texture::Usage::DEFAULT) |
        static_cast<UsageT>(Texture::Usage::GEN_MIPMAPPABLE));
    Texture* tex = Texture::Builder()
            .width((uint32_t)w).height((uint32_t)h)
            .levels(0xff)  // full chain — generateMipmaps allocates them
            .format(internalFormat)
            .usage(usage)
            .build(*engine);
    Texture::PixelBufferDescriptor buffer(data,
        size_t(w * h * forceChannels), pxFormat, Texture::Type::UBYTE,
        (Texture::PixelBufferDescriptor::Callback)&stbi_image_free);
    tex->setImage(*engine, 0, std::move(buffer));
    tex->generateMipmaps(*engine);
    return tex;
}

struct State {
    std::string filameshPath = "examples/filament_demo/resources/suzanne/suzanne.filamesh";
    // Upstream Filament's actual Suzanne PBR textures — these are the ones
    // the texturedLit shader and the normal map's tangent space were
    // authored against.
    std::string textureDir = "modules/filament/assets/models/monkey";

    std::vector<uint8_t> filameshBytes;

    Material* mat = nullptr;
    MaterialInstance* mi = nullptr;
    filamesh::MeshReader::Mesh mesh;
    Texture* albedo = nullptr;
    Texture* normal = nullptr;
    Texture* roughness = nullptr;
    Texture* metallic = nullptr;
    Texture* ao = nullptr;
    Entity sun = {};

    float iblIntensity = 100000.0f;
};

}  // namespace

SampleRegistration register_suzanne_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "suzanne";
    reg.description = "Textured PBR Suzanne (separate albedo/normal/AO/metallic/roughness)";

    reg.registerArgs = [state](mgfx::ArgParser& p) {
        p.addString("suzanne-textures", '\0',
            "Folder with color/normal/ao/metallic/roughness PNGs. "
            "Default: examples/filament_demo/resources/suzanne",
            &state->textureDir);
    };

    reg.create = [state]() -> std::unique_ptr<Sample> {
        if (!readFileToBuffer(state->filameshPath, state->filameshBytes)) return nullptr;

        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · suzanne (textured)";
        sample->configOverrides.iblPrefix = "examples/filament_demo/resources/ibl/ibl";
        sample->configOverrides.iblIntensity = state->iblIntensity;

        sample->setup = [state](Engine* engine, View*, Scene* scene) {
            // Sun, like upstream — supplements IBL with a directional key light.
            state->sun = EntityManager::get().create();
            LightManager::Builder(LightManager::Type::SUN)
                .color({1.0f, 0.95f, 0.85f}).intensity(80000.0f)
                .direction({0.6f, -1.0f, -0.8f}).castShadows(false)
                .build(*engine, state->sun);
            scene->addEntity(state->sun);

            // Compile texturedLit + load the per-channel PNG textures.
            const std::string& d = state->textureDir;
            state->albedo    = loadPngTexture(engine, d + "/color.png",     /*srgb*/ true,  4);
            state->normal    = loadPngTexture(engine, d + "/normal.png",    /*srgb*/ false, 3);
            state->roughness = loadPngTexture(engine, d + "/roughness.png", /*srgb*/ false, 1);
            state->metallic  = loadPngTexture(engine, d + "/metallic.png",  /*srgb*/ false, 1);
            state->ao        = loadPngTexture(engine, d + "/ao.png",        /*srgb*/ false, 1);
            if (!state->albedo || !state->normal || !state->roughness ||
                !state->metallic || !state->ao) {
                std::fprintf(stderr,
                    "suzanne_textured: missing PBR textures in %s — "
                    "expected color/normal/ao/metallic/roughness.png\n", d.c_str());
                return;
            }

            filamat::Package pkg = compileTexturedLit(engine);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);
            state->mi = state->mat->createInstance();
            TextureSampler sampler(TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR,
                                   TextureSampler::MagFilter::LINEAR);
            state->mi->setParameter("albedo",    state->albedo,    sampler);
            state->mi->setParameter("normal",    state->normal,    sampler);
            state->mi->setParameter("roughness", state->roughness, sampler);
            state->mi->setParameter("metallic",  state->metallic,  sampler);
            state->mi->setParameter("ao",        state->ao,        sampler);

            // Load the baked filamesh and bind our material to it. filameshio
            // produces vertex+index buffers with the tangent frame the normal
            // map was authored against.
            state->mesh = filamesh::MeshReader::loadMeshFromBuffer(
                engine, state->filameshBytes.data(), nullptr, nullptr, state->mi);
            scene->addEntity(state->mesh.renderable);

            // Pull camera back so Suzanne fills the frame nicely.
            auto& tcm = engine->getTransformManager();
            auto ti = tcm.getInstance(state->mesh.renderable);
            tcm.setTransform(ti, filament::math::mat4f{});
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            if (state->sun) {
                engine->getLightManager().destroy(state->sun);
                EntityManager::get().destroy(state->sun);
            }
            if (state->mesh.renderable) engine->destroy(state->mesh.renderable);
            if (state->mesh.vertexBuffer) engine->destroy(state->mesh.vertexBuffer);
            if (state->mesh.indexBuffer) engine->destroy(state->mesh.indexBuffer);
            if (state->mi) engine->destroy(state->mi);
            if (state->mat) engine->destroy(state->mat);
            if (state->albedo) engine->destroy(state->albedo);
            if (state->normal) engine->destroy(state->normal);
            if (state->roughness) engine->destroy(state->roughness);
            if (state->metallic) engine->destroy(state->metallic);
            if (state->ao) engine->destroy(state->ao);
        };

        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
