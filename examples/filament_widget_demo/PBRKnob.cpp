#include "PBRKnob.h"

#ifdef __APPLE__

#include "KnobMesh.h"

#include "mgfx.h"
#include "mgfx_canvas.h"

#include <filament/Camera.h>
#include <filament/Material.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/SwapChain.h>
#include <filament/TransformManager.h>
#include <filament/View.h>
#include <filament/Viewport.h>

#include <utils/EntityManager.h>

#include "include/core/SkImage.h"
#include "include/core/SkSamplingOptions.h"

#include <cmath>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_widget {

namespace {
constexpr double kCamNear = 0.1;
constexpr double kCamFar = 10.0;
}  // namespace

PBRKnob::PBRKnob(const mgfx::Rect& bounds,
                 FilamentWidgetSystem* system,
                 int paramIdx)
        : KnobBase(bounds, paramIdx), mSystem(system) {
    if (!mSystem || !mSystem->engine()) return;

    const int initialPx = 256;
    mSlot = mSystem->createSlot(initialPx, initialPx);
    if (!mSlot) return;

    updateCamera();

    mMaterialInstance = mSystem->sphereMaterial()->createInstance();
    mMaterialInstance->setParameter("baseColor", mBaseColor);
    mMaterialInstance->setParameter("roughness", mRoughness);
    mMaterialInstance->setParameter("metallic",  mMetallic);

    buildKnob();

    mLastPixelW = initialPx;
    mLastPixelH = initialPx;
}

PBRKnob::~PBRKnob() {
    if (!mSystem || !mSystem->engine()) return;
    auto* engine = mSystem->engine();
    if (mKnobEntity) {
        engine->destroy(mKnobEntity);
        EntityManager::get().destroy(mKnobEntity);
    }
    if (mVb) engine->destroy(mVb);
    if (mIb) engine->destroy(mIb);
    if (mMaterialInstance) engine->destroy(mMaterialInstance);
    if (mSlot) mSystem->destroySlot(std::move(mSlot));
}

void PBRKnob::updateCamera() {
    if (!mSlot) return;
    const float elevRad = mCamElevDeg * (float)M_PI / 180.0f;
    const float azimRad = mCamAzimDeg * (float)M_PI / 180.0f;
    const float cosElev = std::cos(elevRad);
    const float camX = mCamDist * cosElev * std::sin(azimRad);
    const float camY = mCamDist * std::sin(elevRad);
    const float camZ = mCamDist * cosElev * std::cos(azimRad);
    mSlot->camera->lookAt(
        {camX, camY, camZ}, {0.0f, 0.05f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const double aspect = (mLastPixelW > 0 && mLastPixelH > 0)
        ? (double)mLastPixelW / mLastPixelH : 1.0;
    mSlot->camera->setProjection((double)mCamFovDeg, aspect, kCamNear, kCamFar,
                                 filament::Camera::Fov::VERTICAL);
}

void PBRKnob::buildKnob() {
    auto* engine = mSystem->engine();

    auto mesh = buildKnobMesh();
    using mgfx::filament_demo::LitVertex;
    const uint32_t vertexCount = (uint32_t)mesh.vertices.size();
    const uint32_t indexCount  = (uint32_t)mesh.indices.size();

    mVb = VertexBuffer::Builder()
        .vertexCount(vertexCount)
        .bufferCount(1)
        .attribute(VertexAttribute::POSITION, 0,
                   VertexBuffer::AttributeType::FLOAT3,
                   offsetof(LitVertex, position), sizeof(LitVertex))
        .attribute(VertexAttribute::TANGENTS, 0,
                   VertexBuffer::AttributeType::SHORT4,
                   offsetof(LitVertex, tangents), sizeof(LitVertex))
        .normalized(VertexAttribute::TANGENTS)
        .build(*engine);

    auto* vptr = new LitVertex[vertexCount];
    std::copy(mesh.vertices.begin(), mesh.vertices.end(), vptr);
    mVb->setBufferAt(*engine, 0,
        VertexBuffer::BufferDescriptor(vptr, sizeof(LitVertex) * vertexCount,
            [](void* p, size_t, void*) { delete[] (LitVertex*)p; }));

    auto* iptr = new uint16_t[indexCount];
    std::copy(mesh.indices.begin(), mesh.indices.end(), iptr);
    mIb = IndexBuffer::Builder()
        .indexCount(indexCount)
        .bufferType(IndexBuffer::IndexType::USHORT)
        .build(*engine);
    mIb->setBuffer(*engine,
        IndexBuffer::BufferDescriptor(iptr, sizeof(uint16_t) * indexCount,
            [](void* p, size_t, void*) { delete[] (uint16_t*)p; }));

    mKnobEntity = EntityManager::get().create();
    RenderableManager::Builder(1)
        .boundingBox({{-1, -0.3f, -1}, {1, 0.3f, 1}})
        .material(0, mMaterialInstance)
        .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                  mVb, mIb, 0, indexCount)
        .receiveShadows(false)
        .castShadows(false)
        .build(*engine, mKnobEntity);
    mSlot->scene->addEntity(mKnobEntity);
}

void PBRKnob::ensureSlotSize() {
    if (!mSystem || !mSlot) return;
    auto* engine = mSystem->engine();

    const float scale = mSystem->window()->displayScale();
    int pxW = std::max(1, (int)std::lround(bounds().width()  * scale));
    int pxH = std::max(1, (int)std::lround(bounds().height() * scale));
    if (pxW == mLastPixelW && pxH == mLastPixelH) return;

    engine->destroy(mSlot->swapChain);
    if (!mSlot->bridge->resize(pxW, pxH)) return;
    mSlot->swapChain = engine->createSwapChain(
        mSlot->bridge->cvPixelBuffer(), SwapChain::CONFIG_APPLE_CVPIXELBUFFER);
    mSlot->view->setViewport({0, 0, (uint32_t)pxW, (uint32_t)pxH});
    mLastPixelW = pxW;
    mLastPixelH = pxH;
    updateCamera();
}

void PBRKnob::draw(mgfx::Canvas2D& canvas) {
    if (!mSystem || !mSlot || !mKnobEntity) return;
    auto* engine = mSystem->engine();

    ensureSlotSize();

    const float startAngle = -2.356194f;   // -135 deg
    const float sweep      =  4.712389f;   // 270 deg
    const float angle = startAngle + (float)value() * sweep;

    auto& tcm = engine->getTransformManager();
    tcm.setTransform(tcm.getInstance(mKnobEntity),
        filament::math::mat4f::rotation(angle,
            filament::math::float3{0.0f, 1.0f, 0.0f}));

    if (mSlot->renderer->beginFrame(mSlot->swapChain)) {
        mSlot->renderer->render(mSlot->view);
        mSlot->renderer->endFrame();
    }
    engine->flushAndWait();

    if (!mSlot->bridge->beginAccess()) return;
    auto img = mSlot->bridge->makeImage(mSystem->window()->graphiteRecorder());
    const auto& b = bounds();
    if (img) {
        canvas.drawImage(img.get(), b.left, b.top, b.width(), b.height());
    }
    mSystem->registerActive(mSlot.get());
}

void PBRKnob::setBaseColor(float r, float g, float b) {
    mBaseColor = { r, g, b, 1.0f };
    if (mMaterialInstance) {
        mMaterialInstance->setParameter("baseColor", mBaseColor);
    }
}

void PBRKnob::setRoughness(float r) {
    mRoughness = r;
    if (mMaterialInstance) {
        mMaterialInstance->setParameter("roughness", mRoughness);
    }
}

void PBRKnob::setMetallic(float m) {
    mMetallic = m;
    if (mMaterialInstance) {
        mMaterialInstance->setParameter("metallic", mMetallic);
    }
}

void PBRKnob::setCameraElevation(float degrees) {
    mCamElevDeg = degrees;
    updateCamera();
}

void PBRKnob::setCameraAzimuth(float degrees) {
    mCamAzimDeg = degrees;
    updateCamera();
}

void PBRKnob::setCameraDistance(float dist) {
    mCamDist = dist;
    updateCamera();
}

void PBRKnob::setCameraFov(float degrees) {
    mCamFovDeg = degrees;
    updateCamera();
}

}  // namespace mgfx::filament_widget

#endif  // __APPLE__
