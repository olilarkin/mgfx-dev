#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include "../deferred_settings.h"
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#include <webgpu/webgpu.h>
#include <cstring>
#include <array>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>
#include <vector>
#include <string>
#include <filesystem>
#include <unordered_map>

// Suppress MSVC warnings for cgltf
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4706)  // assignment within conditional
#endif
#include <cgltf.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_dialogs.h>
// stb_image.h is already included by gltf_model.h

// Skia includes for WebP texture loading
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"

// Deferred Rendering Example with Cascaded Shadow Maps and SSAO
// Demonstrates:
// - G-Buffer with multiple render targets (MRT)
// - Cascaded Shadow Mapping (CSM) with 2 cascades
// - Screen Space Ambient Occlusion (SSAO) with blur
// - Deferred lighting pass with shadow and AO sampling
//
// G-Buffer Layout:
// - RT0 (rgba16float): Normal.xy (encoded), Metallic, Roughness
// - RT1 (rgba8unorm):  Albedo.rgb, Reserved
// - Depth (depth24plus-stencil8): Depth + Stencil
//
// SSAO uses hemisphere sampling with random kernel and noise texture

class DeferredRenderingExample : public Example {
public:
    explicit DeferredRenderingExample(mgfx::Context& ctx, std::string sponzaPath = {})
        : ctx_(ctx), window_(ctx.windows()[0]), sponzaPath_(std::move(sponzaPath)) {
        orbitControls_.setDistance(8.0f);
        orbitControls_.setPitch(0.6f);
        orbitControls_.setTarget(glm::vec3(0.0f, 0.0f, 0.0f));

        generateSSAOKernel();
        createGeometry();  // Create uniform buffers always
        createShadowResources();
        createGBufferResources();
        createGBufferPipeline();  // Creates materialBindGroupLayout_
        createShadowPipeline();   // Needs materialBindGroupLayout_ (alpha-tested shadows)
        createLightCullingPipeline();  // Must be after G-buffer resources (needs tile buffer)
        createLightCullingBindGroup(); // Must be after G-buffer resources (needs depth texture)
        createSSAOResources();
        createSSAOPipeline();
        createSSAOBlurPipeline();
        createIBLResources();
        createSSRResources();
        createHiZResources();
        createLightingPipeline();
        createBlitPipeline();  // Must be before createTAAResources (TAA needs blitBindGroupLayout_)
        createTAAResources();
        createBloomResources();
        createLightOrbPipeline();

        // Flag to load embedded Sponza on first render (after all init is complete)
        pendingEmbeddedLoad_ = true;
    }

    ~DeferredRenderingExample() override {
        releaseLightOrbResources();
        releaseBlitResources();
        releaseLightingResources();
        releaseTiledLightingResources();
        releaseSSAOBlurResources();
        releaseSSAOResources();
        releaseGBufferPipeline();
        releaseGBufferResources();
        releaseShadowResources();

        if (envCubemap_) wgpuTextureRelease(envCubemap_);
        if (envCubemapView_) wgpuTextureViewRelease(envCubemapView_);
        if (envSampler_) wgpuSamplerRelease(envSampler_);
        releaseSSRResources();
        releaseHiZResources();
        releaseTAAResources();
        releaseBloomResources();
        if (ssaoKernelBuffer_) wgpuBufferRelease(ssaoKernelBuffer_);
        if (ssaoNoiseTexture_) wgpuTextureRelease(ssaoNoiseTexture_);
        if (ssaoNoiseView_) wgpuTextureViewRelease(ssaoNoiseView_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (lightBuffer_) wgpuBufferRelease(lightBuffer_);
        if (shadowUniformBuffer_) wgpuBufferRelease(shadowUniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);
        releaseModelTextures();
    }

    const char* name() const override { return "Deferred Rendering"; }
    const char* description() const override {
        return "Deferred rendering with G-Buffer (MRT), Cascaded Shadow Maps (CSM), "
               "and Screen Space Ambient Occlusion (SSAO).";
    }

    void onUpdate(float dt) override {
        time_ += dt;
        frameDt_ = std::min(dt, 0.1f);

        // Load embedded Sponza on first update (deferred to ensure all init is complete)
        if (pendingEmbeddedLoad_) {
            pendingEmbeddedLoad_ = false;
            loadDefaultScene();
        }

        // Initialize fireflies after model is loaded (need model bounds)
        if (!firefliesInitialized_ && hasLoadedModel_) {
            initFireflies();
        }

        // Update day/night cycle
        updateDayNightCycle(dt);

        // Check for window resize
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (w != textureWidth_ || h != textureHeight_) {
            recreateResources();
        }
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Update FPS camera movement
        glm::mat4 view;
        if (fpsCameraEnabled_) {
            // Calculate forward and right vectors
            glm::vec3 forward(
                std::cos(fpsPitch_) * std::sin(fpsYaw_),
                std::sin(fpsPitch_),
                std::cos(fpsPitch_) * std::cos(fpsYaw_)
            );
            glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));

            // Move based on input
            float speed = fpsMoveSpeed_ * frameDt_;
            if (fpsForward_) fpsPosition_ += forward * speed;
            if (fpsBackward_) fpsPosition_ -= forward * speed;
            if (fpsLeft_) fpsPosition_ -= right * speed;
            if (fpsRight_) fpsPosition_ += right * speed;
            if (fpsUp_) fpsPosition_.y += speed;
            if (fpsDown_) fpsPosition_.y -= speed;

            view = glm::lookAt(fpsPosition_, fpsPosition_ + forward, glm::vec3(0, 1, 0));
        } else {
            view = orbitControls_.getViewMatrix();
        }

        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        glm::mat4 proj = glm::perspectiveZO(glm::radians(45.0f), aspect, nearPlane_, farPlane_);

        // Apply TAA jitter to projection matrix
        glm::mat4 jitteredProj = applyJitter(proj);
        glm::mat4 mvp = jitteredProj * view;
        glm::mat4 viewProj = jitteredProj * view;

        glm::mat4 invProj = glm::inverse(jitteredProj);
        glm::mat4 invView = glm::inverse(view);
        frameView_ = view;
        frameProj_ = jitteredProj;

        // Sun direction based on time of day
        // Sun angle: 6am = sunrise (0), noon = peak (π/2), 6pm = sunset (π), midnight = nadir (3π/2)
        float sunAngle = (timeOfDay_ - 6.0f) / 24.0f * 2.0f * 3.14159f;
        float sunY = std::sin(sunAngle);
        float sunX = std::cos(sunAngle);

        // Light direction pointing toward the sun (inverted for shadow direction)
        // Add slight tilt on Z axis for more interesting shadows
        glm::vec3 lightDir = glm::normalize(glm::vec3(sunX, -std::max(sunY, -0.1f), 0.2f));

        // Compute cascade matrices
        computeCascadeMatrices(view, proj, lightDir);

        // Update uniforms
        struct Uniforms {
            float mvp[16];
            float view[16];
            float invProj[16];
            float invView[16];
            float camPos[4];
            float lightDir[4];
            float cascadeSplits[4];
            float shadowMatrices[2][16];  // 2 cascade matrices
            float prevMvp[16];            // Previous frame MVP (unjittered) for velocity
            float currMvpNoJitter[16];    // Current frame MVP (unjittered) for velocity
        } uniforms;
        static_assert(sizeof(uniforms) <= kFrameUniformSize);

        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), 64);
        std::memcpy(uniforms.view, glm::value_ptr(view), 64);
        std::memcpy(uniforms.invProj, glm::value_ptr(invProj), 64);
        std::memcpy(uniforms.invView, glm::value_ptr(invView), 64);

        glm::vec3 camPos = fpsCameraEnabled_ ? fpsPosition_ : orbitControls_.getPosition();
        uniforms.camPos[0] = camPos.x;
        uniforms.camPos[1] = camPos.y;
        uniforms.camPos[2] = camPos.z;
        uniforms.camPos[3] = 1.0f;

        uniforms.lightDir[0] = lightDir.x;
        uniforms.lightDir[1] = lightDir.y;
        uniforms.lightDir[2] = lightDir.z;
        uniforms.lightDir[3] = 0.0f;

        // Cascade splits in view space (negative Z)
        uniforms.cascadeSplits[0] = cascadeSplits_[0];
        uniforms.cascadeSplits[1] = cascadeSplits_[1];
        uniforms.cascadeSplits[2] = 0.0f;
        uniforms.cascadeSplits[3] = 0.0f;

        for (int i = 0; i < kNumCascades; ++i) {
            std::memcpy(uniforms.shadowMatrices[i], glm::value_ptr(cascadeMatrices_[i]), 64);
        }

        // Velocity uses unjittered matrices so the TAA jitter itself isn't treated as motion
        const glm::mat4 mvpNoJitter = proj * view;
        if (taaFirstFrame_) prevMvp_ = mvpNoJitter;
        std::memcpy(uniforms.prevMvp, glm::value_ptr(prevMvp_), 64);
        std::memcpy(uniforms.currMvpNoJitter, glm::value_ptr(mvpNoJitter), 64);

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Update light data
        updateLights();

        // Shadow passes (one per cascade)
        for (int cascade = 0; cascade < kNumCascades; ++cascade) {
            renderShadowPass(cascade);
        }

        // G-Buffer pass
        renderGBufferPass();

        // Generate Hi-Z depth pyramid (for accelerated SSR)
        if (hiZEnabled_) {
            generateHiZ();
        }

        // Light culling pass (tiled deferred lighting)
        if (tiledLightingEnabled_) {
            runLightCulling(invProj);
        }

        // SSAO passes
        if (ssaoEnabled_) {
            renderSSAOPass();
            renderSSAOBlurPass();
        }

        // Lighting pass (with shadows and SSAO)
        renderLightingPass();

        // Forward pass for light orbs (additive, after lighting)
        renderLightOrbs();

        // SSR pass (after lighting, reads lighting output)
        renderSSRPass(view, jitteredProj);

        // TAA pass (after SSR, composites lighting + SSR with temporal blending)
        if (taaEnabled_) {
            renderTAAPass();
        }

        // Bloom pass (after TAA)
        renderBloomPass();

        // Store current matrices for next frame's TAA and velocity
        prevViewProj_ = viewProj;
        prevView_ = view;
        prevMvp_ = mvpNoJitter;

        // Update blit uniforms (bloom intensity)
        // WGSL struct: { bloomIntensity: f32, padding: vec3f } = 32 bytes due to vec3f alignment
        struct BlitUniforms {
            float bloomIntensity;
            float ssrWeight;
            float exposure;
            float tonemap;
            float reserved[4];  // buffer is 32 bytes
        } blitUniforms = {};
        const bool useTaaOutput = taaEnabled_ && taaBlitBindGroup_[taaHistoryIndex_];
        blitUniforms.bloomIntensity = bloomEnabled_ ? bloomIntensity_ : 0.0f;
        // TAA output already contains SSR; disabled SSR must not show a stale texture
        blitUniforms.ssrWeight = (ssrEnabled_ && !useTaaOutput) ? 1.0f : 0.0f;
        blitUniforms.exposure = exposure_;
        blitUniforms.tonemap = (visualization_ == 0) ? 1.0f : 0.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), blitUniformBuffer_, 0, &blitUniforms, sizeof(blitUniforms));

        // Blit to screen
        wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
        // Use TAA output when enabled, otherwise use direct blit with SSR compositing
        if (useTaaOutput) {
            // TAA already composited SSR, just blit from history buffer
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, taaBlitBindGroup_[taaHistoryIndex_], 0, nullptr);
        } else {
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
        }
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        // Model loading
        if (ImGui::Button("Load glTF Model...")) {
            openModelDialog();
        }
        if (hasLoadedModel_) {
            ImGui::SameLine();
            if (ImGui::Button("Reset Scene")) {
                hasLoadedModel_ = false;
                useIndexBuffer_ = false;
                if (indexBuffer_) {
                    wgpuBufferRelease(indexBuffer_);
                    indexBuffer_ = nullptr;
                }
                releaseModelTextures();
                // Create a default primitive for the built-in geometry
                createDefaultPrimitive();
                createGeometry();
                orbitControls_.setTarget(glm::vec3(0.0f));
                orbitControls_.setDistance(8.0f);
            }
        }
        ImGui::Separator();
        ImGui::Text("Day/Night Cycle:");
        ImGui::SliderFloat("Time of Day", &timeOfDay_, 0.0f, 24.0f, "%.1f hr");
        ImGui::SliderFloat("Cycle Speed", &cycleSpeed_, 0.0f, 10.0f, "%.1f");
        // Display current state
        float sunAngle = (timeOfDay_ - 6.0f) / 24.0f * 2.0f * 3.14159f;
        float sunY = std::sin(sunAngle);
        bool isNight = sunY < 0.1f;
        ImGui::Text("Status: %s  Fireflies: %s", isNight ? "Night" : "Day", (isNight && firefliesInitialized_) ? "Active" : "Hidden");
        ImGui::Separator();
        ImGui::Text("Camera:");
        if (ImGui::Checkbox("WASD Mode", &fpsCameraEnabled_)) {
            if (fpsCameraEnabled_) {
                // Initialize FPS position from orbit camera
                fpsPosition_ = orbitControls_.getPosition();
                fpsYaw_ = orbitControls_.yaw();
                fpsPitch_ = orbitControls_.pitch();
            }
        }
        if (fpsCameraEnabled_) {
            ImGui::SliderFloat("Move Speed", &fpsMoveSpeed_, 0.1f, 1000.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
            ImGui::Text("WASD: move, Space/Shift: up/down");
            ImGui::Text("Right-click + drag: look");
        }
        ImGui::Separator();
        ImGui::Text("G-Buffer Visualization:");
        const char* vizOptions[] = { "Final", "Albedo", "Normal", "Metallic", "Roughness", "Depth", "Shadow Cascade", "SSAO" };
        ImGui::Combo("View", &visualization_, vizOptions, 8);
        ImGui::SliderFloat("Exposure", &exposure_, 0.1f, 8.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
        ImGui::Separator();
        ImGui::Text("Shadows:");
        ImGui::Checkbox("Enable Shadows", &shadowsEnabled_);
        ImGui::SliderFloat("Shadow Bias", &shadowBias_, 0.0f, 0.02f, "%.4f");
        ImGui::Separator();
        ImGui::Text("SSAO:");
        ImGui::Checkbox("Enable SSAO", &ssaoEnabled_);
        ImGui::SliderFloat("SSAO Radius", &ssaoRadius_, 0.1f, 2.0f);
        ImGui::SliderFloat("SSAO Intensity", &ssaoIntensity_, 0.5f, 3.0f);
        ImGui::SliderFloat("SSAO Bias", &ssaoBias_, 0.0f, 0.1f, "%.3f");
        ImGui::Separator();
        ImGui::Text("IBL (Environment Lighting):");
        ImGui::Checkbox("Enable IBL", &iblEnabled_);
        ImGui::SliderFloat("IBL Diffuse", &iblDiffuseIntensity_, 0.0f, 1.0f);
        ImGui::SliderFloat("IBL Specular", &iblSpecularIntensity_, 0.0f, 2.0f);
        ImGui::Separator();
        ImGui::Text("SSR (Screen Space Reflections):");
        ImGui::Checkbox("Enable SSR", &ssrEnabled_);
        ImGui::Checkbox("Hi-Z Acceleration", &hiZEnabled_);
        ImGui::SliderFloat("SSR Max Distance", &ssrMaxDistance_, 1.0f, 30.0f);
        ImGui::SliderFloat("SSR Thickness", &ssrThickness_, 0.01f, 0.5f);
        ImGui::SliderInt("SSR Max Steps", &ssrMaxSteps_, 16, 128);
        ImGui::Separator();
        ImGui::Text("TAA (Temporal Anti-Aliasing):");
        if (ImGui::Checkbox("Enable TAA", &taaEnabled_)) {
            taaFirstFrame_ = true;  // history is stale after toggling
        }
        ImGui::SliderFloat("TAA Blend Factor", &taaBlendFactor_, 0.01f, 0.5f, "%.2f");
        ImGui::Separator();
        ImGui::Text("Bloom:");
        ImGui::Checkbox("Enable Bloom", &bloomEnabled_);
        ImGui::SliderFloat("Bloom Threshold", &bloomThreshold_, 0.0f, 10.0f);  // HDR luminance
        ImGui::SliderFloat("Bloom Intensity", &bloomIntensity_, 0.0f, 2.0f);
        ImGui::Separator();
        ImGui::Text("Lighting:");
        ImGui::Checkbox("Tiled Lighting", &tiledLightingEnabled_);
        if (tiledLightingEnabled_) {
            ImGui::SliderInt("Tiled Lights", &numTiledLights_, 0, kMaxTotalLights);
            ImGui::Text("Tiles: %ux%u", numTilesX_, numTilesY_);
        }
        ImGui::Text("Firefly Lights: %d (auto)", numPointLights_);
        ImGui::SliderFloat("Ambient", &ambientStrength_, 0.0f, 0.5f);
        ImGui::SliderFloat("Sun Intensity", &sunIntensity_, 0.0f, 3.0f);
        ImGui::Separator();
        ImGui::Text("Visualization:");
        ImGui::Checkbox("Show Light Orbs", &showLightOrbs_);
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        if (fpsCameraEnabled_) {
            // Handle keyboard for WASD even if ImGui has focus (but not if typing in a text field)
            bool imguiWantsText = false;
#ifdef MGFX_HAS_IMGUI
            imguiWantsText = ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
#endif

            switch (event.type) {
                case mgfx::Event::Type::KeyDown: {
                    if (imguiWantsText) break;
                    auto key = static_cast<uint32_t>(event.key.keycode);
                    if (key == SDLK_W) { fpsForward_ = true; return true; }
                    if (key == SDLK_S) { fpsBackward_ = true; return true; }
                    if (key == SDLK_A) { fpsLeft_ = true; return true; }
                    if (key == SDLK_D) { fpsRight_ = true; return true; }
                    if (key == SDLK_SPACE) { fpsUp_ = true; return true; }
                    if (key == SDLK_LSHIFT || key == SDLK_RSHIFT) { fpsDown_ = true; return true; }
                    break;
                }
                case mgfx::Event::Type::KeyUp: {
                    auto key = static_cast<uint32_t>(event.key.keycode);
                    if (key == SDLK_W) { fpsForward_ = false; return true; }
                    if (key == SDLK_S) { fpsBackward_ = false; return true; }
                    if (key == SDLK_A) { fpsLeft_ = false; return true; }
                    if (key == SDLK_D) { fpsRight_ = false; return true; }
                    if (key == SDLK_SPACE) { fpsUp_ = false; return true; }
                    if (key == SDLK_LSHIFT || key == SDLK_RSHIFT) { fpsDown_ = false; return true; }
                    break;
                }
                case mgfx::Event::Type::MouseButtonDown:
                    if (event.button.button == 1 || event.button.button == 3) { fpsMouseLook_ = true; return true; }
                    break;
                case mgfx::Event::Type::MouseButtonUp:
                    if (event.button.button == 1 || event.button.button == 3) { fpsMouseLook_ = false; return true; }
                    break;
                case mgfx::Event::Type::MouseMotion:
                    // Right-click and drag to look around
                    if (fpsMouseLook_) {
                        fpsYaw_ -= event.motion.xrel * fpsLookSensitivity_;
                        fpsPitch_ -= event.motion.yrel * fpsLookSensitivity_;
                        fpsPitch_ = std::clamp(fpsPitch_, -1.5f, 1.5f);
                        return true;
                    }
                    break;
                default:
                    break;
            }
            return false;
        }
        return orbitControls_.onEvent(event);
    }

    bool loadModel(const std::string& path) override {
        if (!loadGltfModel(path)) return false;
        pendingEmbeddedLoad_ = false;  // don't replace an explicitly loaded model with the default scene
        return true;
    }

    bool sceneLoaded() const { return hasLoadedModel_; }
    float timeOfDay() const { return timeOfDay_; }

    void clearCameraInput() {
        fpsForward_ = fpsBackward_ = fpsLeft_ = fpsRight_ = fpsUp_ = fpsDown_ = fpsMouseLook_ = false;
        mgfx::Event event{};
        event.type = mgfx::Event::Type::MouseButtonUp;
        for (int button : {1, 3}) { event.button.button = button; orbitControls_.onEvent(event); }
    }

    void resetCamera() {
        clearCameraInput();
        orbitControls_.setTarget(modelCenter_);
        const float extent = glm::length(modelMax_ - modelMin_);
        orbitControls_.setDistance(extent * .5f);
        orbitControls_.setPitch(.3f);
        orbitControls_.setYaw(.5f);
        fpsPosition_ = glm::vec3(modelCenter_.x, modelMin_.y + (modelMax_.y - modelMin_.y) * .14f, modelCenter_.z);
        fpsYaw_ = 1.57f;
        fpsPitch_ = 0.f;
        taaFirstFrame_ = true;
    }

    void applySettings(const MGFXDeferredSettings& s) {
        if (fpsCameraEnabled_ != s.firstPerson) {
            clearCameraInput();
            // Orbit and walking share the same world, with independent views.
            taaFirstFrame_ = true;
        }
        if (taaEnabled_ != s.taa || visualization_ != s.visualization || timeOfDay_ != s.timeOfDay)
            taaFirstFrame_ = true;
        timeOfDay_ = std::clamp(s.timeOfDay, 0.f, 24.f);
        cycleSpeed_ = std::clamp(s.cycleSpeed, 0.f, 10.f);
        fpsCameraEnabled_ = s.firstPerson;
        fpsMoveSpeed_ = std::clamp(s.moveSpeed, .1f, 1000.f);
        visualization_ = std::clamp(s.visualization, 0, 7);
        exposure_ = std::clamp(s.exposure, .1f, 8.f);
        shadowsEnabled_ = s.shadows;
        shadowBias_ = s.shadowBias;
        ssaoEnabled_ = s.ssao;
        ssaoRadius_ = s.ssaoRadius;
        ssaoIntensity_ = s.ssaoIntensity;
        ssaoBias_ = s.ssaoBias;
        iblEnabled_ = s.ibl;
        iblDiffuseIntensity_ = s.iblDiffuse;
        iblSpecularIntensity_ = s.iblSpecular;
        ssrEnabled_ = s.ssr;
        hiZEnabled_ = s.hiZ;
        ssrMaxDistance_ = s.ssrDistance;
        ssrThickness_ = s.ssrThickness;
        ssrMaxSteps_ = std::clamp(s.ssrSteps, 16, 128);
        taaEnabled_ = s.taa;
        taaBlendFactor_ = s.taaBlend;
        bloomEnabled_ = s.bloom;
        bloomThreshold_ = s.bloomThreshold;
        bloomIntensity_ = s.bloomIntensity;
        tiledLightingEnabled_ = s.tiledLighting;
        numTiledLights_ = std::clamp(s.tiledLights, 0, kMaxTotalLights);
        ambientStrength_ = s.ambient;
        sunIntensity_ = s.sunIntensity;
        showLightOrbs_ = s.lightOrbs;
    }

private:
    OrbitControls orbitControls_;
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::string sponzaPath_;

    // First-person camera
    bool fpsCameraEnabled_ = true;
    glm::vec3 fpsPosition_ = glm::vec3(0.0f, 2.0f, 5.0f);
    float fpsYaw_ = 0.0f;    // Horizontal angle (radians)
    float fpsPitch_ = 0.0f;  // Vertical angle (radians)
    float fpsMoveSpeed_ = 5.0f;  // world units per second (rescaled to the loaded scene)
    float frameDt_ = 1.0f / 60.0f;
    float fpsLookSensitivity_ = 0.003f;
    bool fpsForward_ = false, fpsBackward_ = false, fpsLeft_ = false, fpsRight_ = false;
    bool fpsUp_ = false, fpsDown_ = false;
    bool fpsMouseLook_ = false;

    float time_ = 0.0f;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;
    int visualization_ = 0;
    float exposure_ = 1.0f;
    WGPUBuffer ssaoUniformBuffer_ = nullptr;
    glm::mat4 frameView_ = glm::mat4(1.0f);  // current frame's view matrix
    glm::mat4 frameProj_ = glm::mat4(1.0f);  // current frame's (jittered) projection
    static constexpr WGPUTextureFormat kHdrFormat = WGPUTextureFormat_RGBA16Float;
    static constexpr uint64_t kFrameUniformSize = 576;  // per-frame Uniforms struct (see onRender)
    int numPointLights_ = 4;
    float ambientStrength_ = 0.05f;
    float sunIntensity_ = 1.5f;
    bool shadowsEnabled_ = true;
    float shadowBias_ = 0.005f;

    // SSAO parameters
    bool ssaoEnabled_ = true;
    float ssaoRadius_ = 0.5f;
    float ssaoIntensity_ = 1.5f;
    float ssaoBias_ = 0.025f;

    // IBL parameters
    bool iblEnabled_ = true;
    float iblDiffuseIntensity_ = 0.3f;
    float iblSpecularIntensity_ = 1.0f;

    // SSR parameters
    bool ssrEnabled_ = true;
    float ssrMaxDistance_ = 10.0f;
    float ssrThickness_ = 0.1f;
    int ssrMaxSteps_ = 64;
    float ssrFadeStart_ = 0.8f;  // Start fading at 80% of max distance

    // TAA parameters
    bool taaEnabled_ = true;
    float taaBlendFactor_ = 0.1f;  // How much of current frame to blend (lower = more temporal smoothing)
    int taaJitterIndex_ = 0;
    static constexpr int kTAAJitterSamples = 16;

    // Bloom parameters
    bool bloomEnabled_ = true;
    float bloomThreshold_ = 2.0f;    // HDR luminance above which pixels bloom
    float bloomIntensity_ = 0.1f;    // Bloom contribution to final image
    static constexpr int kBloomMipLevels = 5;  // Number of downsample levels

    // Day/night cycle
    float timeOfDay_ = 12.0f;        // 0-24 hours, start at noon
    float cycleSpeed_ = 1.0f;        // Hours per real-time minute

    // Firefly system
    struct Firefly {
        glm::vec3 basePos;
        glm::vec3 color;
        glm::vec3 phase;      // Random phase offset per axis
        glm::vec3 speed;      // Animation speed per axis
        glm::vec3 amplitude;  // Movement range per axis
    };
    std::vector<Firefly> fireflies_;
    float fireflyTime_ = 0.0f;
    bool firefliesInitialized_ = false;

    // Camera parameters
    float nearPlane_ = 0.1f;
    float farPlane_ = 50.0f;

    // Tiled deferred lighting constants
    static constexpr int kMaxPointLights = 16;        // Legacy uniform buffer limit
    static constexpr int kMaxTotalLights = 1024;      // Total lights for tiled rendering
    static constexpr int kMaxLightsPerTile = 128;     // Max lights per 16x16 tile
    static constexpr uint32_t kTileSize = 16;         // Tile size in pixels

    static constexpr int kNumCascades = 2;
    static constexpr uint32_t kShadowMapSize = 2048;
    static constexpr int kSSAOKernelSize = 32;
    static constexpr int kSSAONoiseSize = 4;

    // Tiled lighting state
    bool tiledLightingEnabled_ = false;
    uint32_t numTilesX_ = 0;
    uint32_t numTilesY_ = 0;
    int numTiledLights_ = 100;  // Number of lights when tiled lighting is enabled

    // Cascade data
    std::array<float, kNumCascades> cascadeSplits_;
    std::array<glm::mat4, kNumCascades> cascadeMatrices_;

    // Buffers
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBuffer lightBuffer_ = nullptr;
    WGPUBuffer shadowUniformBuffer_ = nullptr;

    // Tiled lighting buffers
    WGPUBuffer allLightsBuffer_ = nullptr;        // All lights (storage buffer)
    WGPUBuffer tileLightIndicesBuffer_ = nullptr; // Per-tile light indices
    WGPUBuffer lightCullingUniformBuffer_ = nullptr; // Uniforms for light culling compute
    WGPUBuffer tiledLightingUniformBuffer_ = nullptr; // Uniforms for lighting fragment shader

    // Tiled lighting compute pipeline
    WGPUComputePipeline lightCullingPipeline_ = nullptr;
    WGPUBindGroup lightCullingBindGroup_ = nullptr;
    WGPUBindGroupLayout lightCullingBindGroupLayout_ = nullptr;

    // Shadow map (texture array with 2 layers)
    WGPUTexture shadowMapTexture_ = nullptr;
    std::array<WGPUTextureView, kNumCascades> shadowMapViews_;  // Per-layer views for rendering
    WGPUTextureView shadowMapArrayView_ = nullptr;              // Array view for sampling
    WGPUSampler shadowSampler_ = nullptr;

    // Shadow pass
    WGPURenderPipeline shadowPipeline_ = nullptr;
    WGPURenderPipeline shadowPipelineDoubleSided_ = nullptr;
    WGPUBindGroup shadowBindGroup_ = nullptr;
    WGPUBindGroupLayout shadowBindGroupLayout_ = nullptr;

    // G-Buffer textures
    WGPUTexture gBufferNormalMetallic_ = nullptr;
    WGPUTextureView gBufferNormalMetallicView_ = nullptr;
    WGPUTexture gBufferAlbedo_ = nullptr;
    WGPUTextureView gBufferAlbedoView_ = nullptr;
    WGPUTexture gBufferDepthStencil_ = nullptr;
    WGPUTextureView gBufferDepthStencilView_ = nullptr;

    // Final output
    WGPUTexture outputTexture_ = nullptr;
    WGPUTextureView outputTextureView_ = nullptr;

    // Samplers
    WGPUSampler sampler_ = nullptr;

    // G-Buffer pass
    WGPURenderPipeline gBufferPipeline_ = nullptr;
    WGPURenderPipeline gBufferPipelineDoubleSided_ = nullptr;  // For double-sided materials (no backface culling)
    WGPUBindGroup gBufferBindGroup_ = nullptr;
    WGPUBindGroupLayout gBufferBindGroupLayout_ = nullptr;

    // Lighting pass
    WGPURenderPipeline lightingPipeline_ = nullptr;
    WGPUBindGroup lightingBindGroup_ = nullptr;
    WGPUBindGroupLayout lightingBindGroupLayout_ = nullptr;

    // Blit pass
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBuffer blitUniformBuffer_ = nullptr;
    WGPUSampler blitSampler_ = nullptr;

    // Light orb visualization (forward pass with additive blending)
    WGPURenderPipeline lightOrbPipeline_ = nullptr;
    WGPUBindGroup lightOrbBindGroup_ = nullptr;
    WGPUBindGroupLayout lightOrbBindGroupLayout_ = nullptr;
    bool showLightOrbs_ = true;

    // SSAO kernel and noise
    std::vector<glm::vec4> ssaoKernel_;
    WGPUBuffer ssaoKernelBuffer_ = nullptr;
    WGPUTexture ssaoNoiseTexture_ = nullptr;
    WGPUTextureView ssaoNoiseView_ = nullptr;

    // SSAO pass
    WGPUTexture ssaoTexture_ = nullptr;
    WGPUTextureView ssaoTextureView_ = nullptr;
    WGPURenderPipeline ssaoPipeline_ = nullptr;
    WGPUBindGroup ssaoBindGroup_ = nullptr;
    WGPUBindGroupLayout ssaoBindGroupLayout_ = nullptr;

    // SSAO blur pass
    WGPUTexture ssaoBlurTexture_ = nullptr;
    WGPUTextureView ssaoBlurTextureView_ = nullptr;
    WGPURenderPipeline ssaoBlurPipeline_ = nullptr;
    WGPUBindGroup ssaoBlurBindGroup_ = nullptr;
    WGPUBindGroupLayout ssaoBlurBindGroupLayout_ = nullptr;

    // IBL environment cubemap
    static constexpr uint32_t kEnvMapSize = 256;
    WGPUTexture envCubemap_ = nullptr;
    WGPUTextureView envCubemapView_ = nullptr;
    WGPUSampler envSampler_ = nullptr;

    // SSR (Screen Space Reflections)
    WGPUTexture ssrTexture_ = nullptr;
    WGPUTextureView ssrTextureView_ = nullptr;
    WGPUComputePipeline ssrPipeline_ = nullptr;
    WGPUBindGroup ssrBindGroup_ = nullptr;
    WGPUBindGroupLayout ssrBindGroupLayout_ = nullptr;
    WGPUBuffer ssrUniformBuffer_ = nullptr;

    // Hi-Z (Hierarchical-Z) depth pyramid for accelerated SSR
    static constexpr uint32_t kMaxHiZMipLevels = 12;  // Supports up to 4096x4096
    WGPUTexture hiZTexture_ = nullptr;
    WGPUTextureView hiZTextureView_ = nullptr;  // Full mip chain view
    std::vector<WGPUTextureView> hiZMipViews_;  // Per-mip views for writing
    WGPUComputePipeline hiZCopyPipeline_ = nullptr;  // Copy depth to mip 0
    WGPUComputePipeline hiZPipeline_ = nullptr;       // Downsample mips
    WGPUBindGroup hiZBindGroup_ = nullptr;  // For mip 0 (copy from depth)
    std::vector<WGPUBindGroup> hiZDownsampleBindGroups_;  // For mips 1+
    WGPUBindGroupLayout hiZCopyBindGroupLayout_ = nullptr;  // For depth input
    WGPUBindGroupLayout hiZBindGroupLayout_ = nullptr;      // For float input
    std::vector<WGPUBuffer> hiZUniformBuffers_;  // Keep for bind group references
    uint32_t hiZMipCount_ = 0;
    bool hiZEnabled_ = true;

    // TAA (Temporal Anti-Aliasing)
    WGPUTexture taaHistoryTexture_[2] = {nullptr, nullptr};  // Ping-pong history
    WGPUTextureView taaHistoryView_[2] = {nullptr, nullptr};
    WGPUTexture velocityTexture_ = nullptr;
    WGPUTextureView velocityTextureView_ = nullptr;
    WGPUComputePipeline taaPipeline_ = nullptr;
    WGPUBindGroup taaBindGroup_[2] = {nullptr, nullptr};  // One for each history direction
    WGPUBindGroupLayout taaBindGroupLayout_ = nullptr;
    WGPUBuffer taaUniformBuffer_ = nullptr;
    WGPUBindGroup taaBlitBindGroup_[2] = {nullptr, nullptr};  // Blit bind groups for each history buffer
    int taaHistoryIndex_ = 0;  // Which history buffer to read from
    glm::mat4 prevViewProj_ = glm::mat4(1.0f);
    glm::mat4 prevView_ = glm::mat4(1.0f);
    glm::mat4 prevMvp_ = glm::mat4(1.0f);  // Previous frame MVP for velocity buffer
    bool taaFirstFrame_ = true;

    // Bloom
    WGPUTexture bloomTextures_[kBloomMipLevels] = {};      // Downsample chain
    WGPUTextureView bloomViews_[kBloomMipLevels] = {};
    WGPUTexture bloomBlurTextures_[kBloomMipLevels] = {};  // Blur intermediate
    WGPUTextureView bloomBlurViews_[kBloomMipLevels] = {};
    WGPUComputePipeline bloomDownsamplePipeline_ = nullptr;
    WGPUComputePipeline bloomBlurPipeline_ = nullptr;
    WGPUComputePipeline bloomUpsamplePipeline_ = nullptr;
    WGPUBindGroupLayout bloomBindGroupLayout_ = nullptr;
    WGPUBindGroup bloomDownsampleBindGroups_[kBloomMipLevels] = {};
    WGPUBindGroup bloomBlurHBindGroups_[kBloomMipLevels] = {};
    WGPUBindGroup bloomBlurVBindGroups_[kBloomMipLevels] = {};
    WGPUBindGroup bloomUpsampleBindGroups_[kBloomMipLevels] = {};
    WGPUBuffer bloomUniformBuffer_ = nullptr;
    WGPUBindGroup bloomSourceBindGroups_[2] = {};  // first downsample reading TAA history [0]/[1]
    static constexpr uint64_t kBloomUniformStride = 256;  // minUniformBufferOffsetAlignment
    WGPUSampler bloomSampler_ = nullptr;

    // Vertex data
    static constexpr size_t kNumCubeVertices = 36;
    static constexpr size_t kNumPlaneVertices = 6;
    static constexpr size_t kVertexStride = 11 * sizeof(float);
    size_t totalVertices_ = 0;

    // glTF loading
    mgfx::ResourceManager resources_;
    sk_sp<SkData> gltfData_;  // Keep alive for cgltf
    sk_sp<SkData> binData_;   // Keep alive for buffer data
    std::string embeddedTextureDir_;  // "res://<dir>/" when loading an embedded model, else empty
    std::string modelPath_;
    std::string modelDir_;
    bool hasLoadedModel_ = false;
    bool pendingEmbeddedLoad_ = false;
    WGPUBuffer indexBuffer_ = nullptr;
    size_t indexCount_ = 0;
    bool useIndexBuffer_ = false;
    std::unique_ptr<mgfx::dialogs::DialogContext> dialogs_;

    // Model bounds for auto-fitting camera
    glm::vec3 modelMin_ = glm::vec3(0.0f);
    glm::vec3 modelMax_ = glm::vec3(0.0f);

    // Multi-material support
    struct CachedTexture {
        WGPUTexture texture = nullptr;
        WGPUTextureView view = nullptr;
    };

    // Per-material glTF factors (matches MaterialParams in the G-buffer/shadow shaders)
    struct MaterialParams {
        float baseColorFactor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        float metallicFactor = 1.0f;
        float roughnessFactor = 1.0f;
        float alphaCutoff = 0.5f;               // < 0: opaque (never discard)
        float hasMetallicRoughnessTexture = 1.0f;
    };

    struct Primitive {
        uint32_t firstIndex;
        uint32_t indexCount;
        int32_t baseVertex;
        WGPUBindGroup materialBindGroup;  // Per-primitive material bind group
        bool doubleSided = false;         // Whether to disable backface culling
    };

    std::vector<Primitive> primitives_;
    std::unordered_map<std::string, CachedTexture> textureCache_;
    WGPUBindGroupLayout materialBindGroupLayout_ = nullptr;  // Layout for per-material bind group
    WGPUSampler modelSampler_ = nullptr;
    bool hasModelTextures_ = false;

    // Default textures for missing materials
    CachedTexture defaultAlbedo_;
    CachedTexture defaultNormal_;
    CachedTexture defaultMetallicRoughness_;

    glm::vec3 modelCenter_ = glm::vec3(0.0f);
    float modelScale_ = 1.0f;

    void computeCascadeMatrices(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& lightDir) {
        (void)proj;  // Using custom cascade projection instead

        // Cascade split distances (practical split scheme)
        cascadeSplits_[0] = nearPlane_ + (farPlane_ - nearPlane_) * 0.1f;  // Near cascade
        cascadeSplits_[1] = farPlane_;  // Far cascade

        float lastSplit = nearPlane_;

        for (int i = 0; i < kNumCascades; ++i) {
            float splitNear = lastSplit;
            float splitFar = cascadeSplits_[i];

            // Create a sub-frustum projection for this cascade
            float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
            glm::mat4 cascadeProj = glm::perspectiveZO(glm::radians(45.0f), aspect, splitNear, splitFar);
            glm::mat4 cascadeInvViewProj = glm::inverse(cascadeProj * view);

            // Frustum corners in NDC
            std::array<glm::vec4, 8> frustumCorners = {
                glm::vec4(-1, -1, 0, 1), glm::vec4(1, -1, 0, 1),
                glm::vec4(-1,  1, 0, 1), glm::vec4(1,  1, 0, 1),
                glm::vec4(-1, -1, 1, 1), glm::vec4(1, -1, 1, 1),
                glm::vec4(-1,  1, 1, 1), glm::vec4(1,  1, 1, 1)
            };

            // Transform to world space
            glm::vec3 center(0.0f);
            for (auto& corner : frustumCorners) {
                corner = cascadeInvViewProj * corner;
                corner /= corner.w;
                center += glm::vec3(corner);
            }
            center /= 8.0f;

            // Calculate bounding sphere radius
            float radius = 0.0f;
            for (const auto& corner : frustumCorners) {
                float dist = glm::length(glm::vec3(corner) - center);
                radius = std::max(radius, dist);
            }

            // Round up to reduce shadow edge swimming
            radius = std::ceil(radius * 16.0f) / 16.0f;

            // Light view matrix (looking along light direction)
            glm::vec3 lightPos = center - lightDir * radius * 2.0f;
            glm::mat4 lightView = glm::lookAt(lightPos, center, glm::vec3(0, 1, 0));

            // Orthographic projection for the cascade
            glm::mat4 lightProj = glm::orthoZO(-radius, radius, -radius, radius, 0.0f, radius * 4.0f);

            cascadeMatrices_[i] = lightProj * lightView;
            lastSplit = splitFar;
        }
    }

    void releaseShadowResources() {
        if (shadowBindGroup_) { wgpuBindGroupRelease(shadowBindGroup_); shadowBindGroup_ = nullptr; }
        if (shadowBindGroupLayout_) { wgpuBindGroupLayoutRelease(shadowBindGroupLayout_); shadowBindGroupLayout_ = nullptr; }
        if (shadowPipeline_) { wgpuRenderPipelineRelease(shadowPipeline_); shadowPipeline_ = nullptr; }
        if (shadowPipelineDoubleSided_) { wgpuRenderPipelineRelease(shadowPipelineDoubleSided_); shadowPipelineDoubleSided_ = nullptr; }
        if (shadowMapArrayView_) { wgpuTextureViewRelease(shadowMapArrayView_); shadowMapArrayView_ = nullptr; }
        for (auto& view : shadowMapViews_) {
            if (view) { wgpuTextureViewRelease(view); view = nullptr; }
        }
        if (shadowMapTexture_) { wgpuTextureRelease(shadowMapTexture_); shadowMapTexture_ = nullptr; }
        if (shadowSampler_) { wgpuSamplerRelease(shadowSampler_); shadowSampler_ = nullptr; }
    }

    void releaseGBufferResources() {
        if (gBufferNormalMetallicView_) { wgpuTextureViewRelease(gBufferNormalMetallicView_); gBufferNormalMetallicView_ = nullptr; }
        if (gBufferNormalMetallic_) { wgpuTextureRelease(gBufferNormalMetallic_); gBufferNormalMetallic_ = nullptr; }
        if (gBufferAlbedoView_) { wgpuTextureViewRelease(gBufferAlbedoView_); gBufferAlbedoView_ = nullptr; }
        if (gBufferAlbedo_) { wgpuTextureRelease(gBufferAlbedo_); gBufferAlbedo_ = nullptr; }
        if (gBufferDepthStencilView_) { wgpuTextureViewRelease(gBufferDepthStencilView_); gBufferDepthStencilView_ = nullptr; }
        if (gBufferDepthStencil_) { wgpuTextureRelease(gBufferDepthStencil_); gBufferDepthStencil_ = nullptr; }
        if (outputTextureView_) { wgpuTextureViewRelease(outputTextureView_); outputTextureView_ = nullptr; }
        if (outputTexture_) { wgpuTextureRelease(outputTexture_); outputTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void releaseGBufferPipeline() {
        if (gBufferBindGroup_) { wgpuBindGroupRelease(gBufferBindGroup_); gBufferBindGroup_ = nullptr; }
        if (gBufferBindGroupLayout_) { wgpuBindGroupLayoutRelease(gBufferBindGroupLayout_); gBufferBindGroupLayout_ = nullptr; }
        if (materialBindGroupLayout_) { wgpuBindGroupLayoutRelease(materialBindGroupLayout_); materialBindGroupLayout_ = nullptr; }
        if (gBufferPipeline_) { wgpuRenderPipelineRelease(gBufferPipeline_); gBufferPipeline_ = nullptr; }
        if (gBufferPipelineDoubleSided_) { wgpuRenderPipelineRelease(gBufferPipelineDoubleSided_); gBufferPipelineDoubleSided_ = nullptr; }
    }

    void releaseLightingResources() {
        if (lightingBindGroup_) { wgpuBindGroupRelease(lightingBindGroup_); lightingBindGroup_ = nullptr; }
        if (lightingBindGroupLayout_) { wgpuBindGroupLayoutRelease(lightingBindGroupLayout_); lightingBindGroupLayout_ = nullptr; }
        if (lightingPipeline_) { wgpuRenderPipelineRelease(lightingPipeline_); lightingPipeline_ = nullptr; }
    }

    void releaseTiledLightingResources() {
        if (lightCullingBindGroup_) { wgpuBindGroupRelease(lightCullingBindGroup_); lightCullingBindGroup_ = nullptr; }
        if (lightCullingBindGroupLayout_) { wgpuBindGroupLayoutRelease(lightCullingBindGroupLayout_); lightCullingBindGroupLayout_ = nullptr; }
        if (lightCullingPipeline_) { wgpuComputePipelineRelease(lightCullingPipeline_); lightCullingPipeline_ = nullptr; }
        if (allLightsBuffer_) { wgpuBufferRelease(allLightsBuffer_); allLightsBuffer_ = nullptr; }
        if (tileLightIndicesBuffer_) { wgpuBufferRelease(tileLightIndicesBuffer_); tileLightIndicesBuffer_ = nullptr; }
        if (lightCullingUniformBuffer_) { wgpuBufferRelease(lightCullingUniformBuffer_); lightCullingUniformBuffer_ = nullptr; }
        if (tiledLightingUniformBuffer_) { wgpuBufferRelease(tiledLightingUniformBuffer_); tiledLightingUniformBuffer_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitUniformBuffer_) { wgpuBufferRelease(blitUniformBuffer_); blitUniformBuffer_ = nullptr; }
        if (blitSampler_) { wgpuSamplerRelease(blitSampler_); blitSampler_ = nullptr; }
    }

    void recreateResources() {
        releaseBloomResources();
        releaseBlitResources();
        releaseLightingResources();
        releaseTAAResources();
        releaseHiZResources();
        releaseSSRResources();
        releaseSSAOBlurResources();
        releaseSSAOResources();
        releaseGBufferResources();
        createGBufferResources();
        createLightCullingBindGroup(); // Recreate bind group with new depth texture
        createSSAOResources();
        createSSAOPipeline();
        createSSAOBlurPipeline();
        createSSRResources();
        createHiZResources();
        createLightingPipeline();
        createBlitPipeline();  // Must be before createTAAResources (TAA needs blitBindGroupLayout_)
        createTAAResources();
        createBloomResources();
        taaFirstFrame_ = true;  // Reset TAA history on resize
    }

    float rand01() {
        static std::mt19937 gen(42);  // Fixed seed for reproducibility
        static std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        return dist(gen);
    }

    void initFireflies() {
        const glm::vec3 colors[] = {
            {1.0f, 0.9f, 0.5f}, {0.5f, 1.0f, 0.8f}, {1.0f, 0.5f, 0.8f},
            {0.8f, 0.6f, 1.0f}, {0.5f, 0.8f, 1.0f}, {1.0f, 0.7f, 0.4f},
            {0.6f, 1.0f, 0.6f}, {1.0f, 0.4f, 0.4f}
        };

        fireflies_.clear();

        // Scale firefly distribution based on model size
        float modelExtent = glm::length(modelMax_ - modelMin_);
        float spreadX = modelExtent > 0 ? modelExtent * 0.3f : 10.0f;
        float spreadZ = modelExtent > 0 ? modelExtent * 0.15f : 5.0f;
        // Eye-level band relative to model size (~100-300 units for Sponza's ~4500 extent)
        float baseHeight = modelExtent > 0 ? modelMin_.y + modelExtent * 0.022f : 1.5f;
        float heightRange = modelExtent > 0 ? modelExtent * 0.044f : 3.0f;

        for (int i = 0; i < 10; i++) {
            Firefly f;
            // Random position in scene
            f.basePos = glm::vec3(
                modelCenter_.x + (rand01() - 0.5f) * spreadX,
                baseHeight + rand01() * heightRange,
                modelCenter_.z + (rand01() - 0.5f) * spreadZ
            );
            f.color = colors[i % 8];
            f.phase = glm::vec3(rand01(), rand01(), rand01()) * 6.28f;
            f.speed = glm::vec3(0.08f + rand01() * 0.12f, 0.06f + rand01() * 0.08f, 0.08f + rand01() * 0.12f);
            // Amplitudes in "metre-ish" units scaled to the scene (Sponza extent ~42)
            const float s = modelExtent > 0 ? modelExtent / 42.0f : 1.0f;
            f.amplitude = glm::vec3(1.5f + rand01() * 2.0f, 0.5f + rand01() * 1.0f, 1.5f + rand01() * 2.0f) * s;
            fireflies_.push_back(f);
        }
        firefliesInitialized_ = true;
    }

    void updateDayNightCycle(float dt) {
        // Advance time (1 hour per 10 seconds at cycleSpeed_=1)
        timeOfDay_ += dt * cycleSpeed_ / 10.0f;
        if (timeOfDay_ >= 24.0f) timeOfDay_ -= 24.0f;
        if (timeOfDay_ < 0.0f) timeOfDay_ += 24.0f;

        // Update firefly animation time
        fireflyTime_ += dt;
    }

    void updateLights() {
        struct PointLight {
            float position[4];
            float color[4];
        };

        struct LightData {
            PointLight lights[kMaxPointLights];
            int numLights;
            float ambient;
            int visualization;
            int shadowsEnabled;
            float shadowBias;
            float sunIntensity;
            int ssaoEnabled;
            float ssaoIntensity;
            int iblEnabled;
            float iblDiffuseIntensity;
            float iblSpecularIntensity;
            int tiledLightingEnabled;
            float skyIntensity;
            float padding[3];
        } lightData = {};

        // Calculate day/night factor based on time of day
        // Sun angle: 6am = sunrise (0), noon = peak (π/2), 6pm = sunset (π), midnight = nadir (3π/2)
        float sunAngle = (timeOfDay_ - 6.0f) / 24.0f * 2.0f * 3.14159f;
        float sunY = std::sin(sunAngle);

        // Fireflies only visible at night (when sun is below horizon)
        bool isNight = sunY < 0.1f;
        float nightFactor = isNight ? std::clamp(1.0f - (sunY + 0.2f) / 0.3f, 0.0f, 1.0f) : 0.0f;

        // Determine number of visible lights
        int numVisibleLights = 0;
        if (firefliesInitialized_ && isNight) {
            numVisibleLights = std::min(static_cast<int>(fireflies_.size()), kMaxPointLights);
        }

        // Daylight factors: sky/ambient fade to a dim moonlit level at night, and the
        // sun's direct light fades out as it reaches the horizon
        const float dayFactor = glm::smoothstep(-0.15f, 0.25f, sunY);
        const float skyLight = glm::mix(0.04f, 1.0f, dayFactor);
        const float sunFactor = glm::smoothstep(-0.02f, 0.12f, sunY);

        lightData.numLights = numVisibleLights;
        lightData.ambient = ambientStrength_ * skyLight;
        lightData.skyIntensity = skyLight;
        lightData.visualization = visualization_;
        lightData.shadowsEnabled = shadowsEnabled_ ? 1 : 0;
        lightData.shadowBias = shadowBias_;
        lightData.sunIntensity = sunIntensity_ * sunFactor;
        lightData.ssaoEnabled = ssaoEnabled_ ? 1 : 0;
        lightData.ssaoIntensity = ssaoIntensity_;
        lightData.iblEnabled = iblEnabled_ ? 1 : 0;
        lightData.iblDiffuseIntensity = iblDiffuseIntensity_ * skyLight;
        lightData.iblSpecularIntensity = iblSpecularIntensity_ * skyLight;
        lightData.tiledLightingEnabled = tiledLightingEnabled_ ? 1 : 0;

        // Update firefly positions and colors
        if (firefliesInitialized_) {
            for (int i = 0; i < static_cast<int>(fireflies_.size()) && i < kMaxPointLights; ++i) {
                const auto& f = fireflies_[i];

                // Animate position using sine waves
                glm::vec3 offset(
                    std::sin(fireflyTime_ * f.speed.x + f.phase.x) * f.amplitude.x,
                    std::sin(fireflyTime_ * f.speed.y + f.phase.y) * f.amplitude.y,
                    std::sin(fireflyTime_ * f.speed.z + f.phase.z) * f.amplitude.z
                );
                glm::vec3 pos = f.basePos + offset;

                lightData.lights[i].position[0] = pos.x;
                lightData.lights[i].position[1] = pos.y;
                lightData.lights[i].position[2] = pos.z;
                lightData.lights[i].position[3] = fireflyRange();  // light range (world units)

                // Color with night intensity
                lightData.lights[i].color[0] = f.color.r * nightFactor;
                lightData.lights[i].color[1] = f.color.g * nightFactor;
                lightData.lights[i].color[2] = f.color.b * nightFactor;
                lightData.lights[i].color[3] = 3.0f * nightFactor;  // Intensity at the light
            }
        }

        // Fill remaining lights with zeros
        for (int i = static_cast<int>(fireflies_.size()); i < kMaxPointLights; ++i) {
            lightData.lights[i].position[0] = 0.0f;
            lightData.lights[i].position[1] = 0.0f;
            lightData.lights[i].position[2] = 0.0f;
            lightData.lights[i].position[3] = 1.0f;
            lightData.lights[i].color[0] = 0.0f;
            lightData.lights[i].color[1] = 0.0f;
            lightData.lights[i].color[2] = 0.0f;
            lightData.lights[i].color[3] = 0.0f;
        }

        // Update numPointLights_ for light orb rendering
        numPointLights_ = numVisibleLights;

        wgpuQueueWriteBuffer(ctx_.queue(), lightBuffer_, 0, &lightData, sizeof(lightData));

        // Update tiled lighting buffer if enabled
        if (tiledLightingEnabled_ && allLightsBuffer_) {
            updateTiledLights();
        }
    }

    // Firefly light range scaled to the scene (~3.4 m in the metre-scale Sponza)
    float fireflyRange() const {
        const float extent = glm::length(modelMax_ - modelMin_);
        return extent > 0.0f ? extent * 0.08f : 4.0f;
    }

    void updateTiledLights() {
        // Generate lights scattered around the scene for tiled lighting
        // Using model bounds to distribute lights appropriately
        std::vector<float> tiledLightsData(numTiledLights_ * 8);  // position(4) + color(4) per light

        float modelExtent = glm::length(modelMax_ - modelMin_);
        float sceneRadius = modelExtent > 0 ? modelExtent * 0.5f : 10.0f;
        float sceneHeight = modelExtent > 0 ? (modelMax_.y - modelMin_.y) : 5.0f;

        for (int i = 0; i < numTiledLights_; ++i) {
            // Distribute lights in a grid pattern with some animation
            float goldenAngle = 2.399963f;  // Golden angle in radians
            float t = static_cast<float>(i) / static_cast<float>(numTiledLights_);

            // Fibonacci spiral distribution
            float phi = static_cast<float>(i) * goldenAngle + time_ * 0.2f;
            float r = sceneRadius * std::sqrt(t) * 0.8f;

            // Position with some vertical variation
            float x = modelCenter_.x + std::cos(phi) * r;
            // From just above the floor up to ~half the scene height (where the camera is)
            float y = modelMin_.y + sceneHeight * (0.1f + 0.4f * (std::sin(static_cast<float>(i) * 0.5f + time_ * 0.3f) + 1.0f) * 0.5f);
            float z = modelCenter_.z + std::sin(phi) * r;

            tiledLightsData[i * 8 + 0] = x;
            tiledLightsData[i * 8 + 1] = y;
            tiledLightsData[i * 8 + 2] = z;
            tiledLightsData[i * 8 + 3] = modelExtent > 0 ? modelExtent * 0.08f : 4.0f;  // range

            // Color with rainbow variation
            float hue = t + time_ * 0.05f;
            tiledLightsData[i * 8 + 4] = std::abs(std::sin(hue * 6.28f));
            tiledLightsData[i * 8 + 5] = std::abs(std::sin((hue + 0.33f) * 6.28f));
            tiledLightsData[i * 8 + 6] = std::abs(std::sin((hue + 0.66f) * 6.28f));
            tiledLightsData[i * 8 + 7] = 3.0f;  // Intensity
        }

        wgpuQueueWriteBuffer(ctx_.queue(), allLightsBuffer_, 0, tiledLightsData.data(),
                            tiledLightsData.size() * sizeof(float));

        // Update tiled lighting uniforms for fragment shader
        struct TiledLightingUniforms {
            uint32_t tileCountX;
            uint32_t tileCountY;
            uint32_t numLights;
            uint32_t padding;
        } tiledUniforms;
        tiledUniforms.tileCountX = numTilesX_;
        tiledUniforms.tileCountY = numTilesY_;
        tiledUniforms.numLights = static_cast<uint32_t>(numTiledLights_);
        tiledUniforms.padding = 0;

        wgpuQueueWriteBuffer(ctx_.queue(), tiledLightingUniformBuffer_, 0, &tiledUniforms, sizeof(tiledUniforms));
    }

    void generateSSAOKernel() {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);

        ssaoKernel_.resize(kSSAOKernelSize);
        for (int i = 0; i < kSSAOKernelSize; ++i) {
            // Generate random vector in hemisphere
            glm::vec3 sample(
                dist(gen) * 2.0f - 1.0f,
                dist(gen) * 2.0f - 1.0f,
                dist(gen)  // Only positive Z (hemisphere)
            );
            sample = glm::normalize(sample);
            sample *= dist(gen);

            // Scale samples to be more distributed near origin
            float scale = static_cast<float>(i) / static_cast<float>(kSSAOKernelSize);
            scale = 0.1f + scale * scale * 0.9f;  // lerp(0.1, 1.0, scale*scale)
            sample *= scale;

            ssaoKernel_[i] = glm::vec4(sample, 0.0f);
        }
    }

    void createSSAOResources() {
        WGPUDevice device = ctx_.device();

        // Create SSAO output texture (single channel, but using RG8 for better filtering)
        WGPUTextureDescriptor texDesc = {};
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.size = {textureWidth_, textureHeight_, 1};
        texDesc.format = WGPUTextureFormat_R8Unorm;
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        ssaoTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_R8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        ssaoTextureView_ = wgpuTextureCreateView(ssaoTexture_, &viewDesc);

        // Create SSAO blur output texture
        ssaoBlurTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
        ssaoBlurTextureView_ = wgpuTextureCreateView(ssaoBlurTexture_, &viewDesc);

        // Create kernel buffer (only once if not already created)
        if (!ssaoKernelBuffer_) {
            WGPUBufferDescriptor bufDesc = {};
            bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
            bufDesc.size = sizeof(glm::vec4) * kSSAOKernelSize;
            ssaoKernelBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);
            wgpuQueueWriteBuffer(ctx_.queue(), ssaoKernelBuffer_, 0, ssaoKernel_.data(),
                                 sizeof(glm::vec4) * kSSAOKernelSize);
        }

        // Create noise texture (only once if not already created)
        if (!ssaoNoiseTexture_) {
            std::random_device rd;
            std::mt19937 gen(rd());
            std::uniform_real_distribution<float> dist(0.0f, 1.0f);

            std::vector<uint8_t> noiseData(kSSAONoiseSize * kSSAONoiseSize * 4);
            for (int i = 0; i < kSSAONoiseSize * kSSAONoiseSize; ++i) {
                // Random rotation vectors around Z axis
                float angle = dist(gen) * 2.0f * 3.14159f;
                noiseData[i * 4 + 0] = static_cast<uint8_t>((std::cos(angle) * 0.5f + 0.5f) * 255.0f);
                noiseData[i * 4 + 1] = static_cast<uint8_t>((std::sin(angle) * 0.5f + 0.5f) * 255.0f);
                noiseData[i * 4 + 2] = 0;
                noiseData[i * 4 + 3] = 255;
            }

            WGPUTextureDescriptor noiseTexDesc = {};
            noiseTexDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
            noiseTexDesc.dimension = WGPUTextureDimension_2D;
            noiseTexDesc.size = {kSSAONoiseSize, kSSAONoiseSize, 1};
            noiseTexDesc.format = WGPUTextureFormat_RGBA8Unorm;
            noiseTexDesc.mipLevelCount = 1;
            noiseTexDesc.sampleCount = 1;
            ssaoNoiseTexture_ = wgpuDeviceCreateTexture(device, &noiseTexDesc);

            WGPUTextureViewDescriptor noiseViewDesc = {};
            noiseViewDesc.format = WGPUTextureFormat_RGBA8Unorm;
            noiseViewDesc.dimension = WGPUTextureViewDimension_2D;
            noiseViewDesc.mipLevelCount = 1;
            noiseViewDesc.arrayLayerCount = 1;
            ssaoNoiseView_ = wgpuTextureCreateView(ssaoNoiseTexture_, &noiseViewDesc);

            // Upload noise data
            WGPUTexelCopyBufferLayout layout = {};
            layout.bytesPerRow = kSSAONoiseSize * 4;
            layout.rowsPerImage = kSSAONoiseSize;

            WGPUTexelCopyTextureInfo dest = {};
            dest.texture = ssaoNoiseTexture_;
            dest.mipLevel = 0;

            WGPUExtent3D extent = {kSSAONoiseSize, kSSAONoiseSize, 1};
            wgpuQueueWriteTexture(ctx_.queue(), &dest, noiseData.data(), noiseData.size(), &layout, &extent);
        }
    }

    void releaseSSAOResources() {
        if (ssaoBindGroup_) { wgpuBindGroupRelease(ssaoBindGroup_); ssaoBindGroup_ = nullptr; }
        if (ssaoUniformBuffer_) { wgpuBufferRelease(ssaoUniformBuffer_); ssaoUniformBuffer_ = nullptr; }
        if (ssaoBindGroupLayout_) { wgpuBindGroupLayoutRelease(ssaoBindGroupLayout_); ssaoBindGroupLayout_ = nullptr; }
        if (ssaoPipeline_) { wgpuRenderPipelineRelease(ssaoPipeline_); ssaoPipeline_ = nullptr; }
        if (ssaoTextureView_) { wgpuTextureViewRelease(ssaoTextureView_); ssaoTextureView_ = nullptr; }
        if (ssaoTexture_) { wgpuTextureRelease(ssaoTexture_); ssaoTexture_ = nullptr; }
    }

    void releaseSSAOBlurResources() {
        if (ssaoBlurBindGroup_) { wgpuBindGroupRelease(ssaoBlurBindGroup_); ssaoBlurBindGroup_ = nullptr; }
        if (ssaoBlurBindGroupLayout_) { wgpuBindGroupLayoutRelease(ssaoBlurBindGroupLayout_); ssaoBlurBindGroupLayout_ = nullptr; }
        if (ssaoBlurPipeline_) { wgpuRenderPipelineRelease(ssaoBlurPipeline_); ssaoBlurPipeline_ = nullptr; }
        if (ssaoBlurTextureView_) { wgpuTextureViewRelease(ssaoBlurTextureView_); ssaoBlurTextureView_ = nullptr; }
        if (ssaoBlurTexture_) { wgpuTextureRelease(ssaoBlurTexture_); ssaoBlurTexture_ = nullptr; }
    }

    void createIBLResources() {
        if (envCubemap_) return;  // Already created

        WGPUDevice device = ctx_.device();

        // Create cubemap texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.size = {kEnvMapSize, kEnvMapSize, 6};  // 6 faces
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        envCubemap_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Create cube view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_Cube;
        viewDesc.baseMipLevel = 0;
        viewDesc.mipLevelCount = 1;
        viewDesc.baseArrayLayer = 0;
        viewDesc.arrayLayerCount = 6;
        envCubemapView_ = wgpuTextureCreateView(envCubemap_, &viewDesc);

        // Create sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        envSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Generate procedural sky gradient for each face
        std::vector<uint8_t> faceData(kEnvMapSize * kEnvMapSize * 4);

        // Face directions: +X, -X, +Y, -Y, +Z, -Z
        for (int face = 0; face < 6; ++face) {
            for (uint32_t y = 0; y < kEnvMapSize; ++y) {
                for (uint32_t x = 0; x < kEnvMapSize; ++x) {
                    // Calculate direction for this texel
                    float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kEnvMapSize) * 2.0f - 1.0f;
                    float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kEnvMapSize) * 2.0f - 1.0f;

                    glm::vec3 dir;
                    switch (face) {
                        case 0: dir = glm::vec3( 1, -v, -u); break;  // +X
                        case 1: dir = glm::vec3(-1, -v,  u); break;  // -X
                        case 2: dir = glm::vec3( u,  1,  v); break;  // +Y
                        case 3: dir = glm::vec3( u, -1, -v); break;  // -Y
                        case 4: dir = glm::vec3( u, -v,  1); break;  // +Z
                        case 5: dir = glm::vec3(-u, -v, -1); break;  // -Z
                    }
                    dir = glm::normalize(dir);

                    // Sky gradient: blue at top, orange at horizon, dark blue below
                    float elevation = dir.y;

                    glm::vec3 skyColor;
                    if (elevation > 0.0f) {
                        // Above horizon: blend from horizon to zenith
                        glm::vec3 zenith(0.2f, 0.4f, 0.8f);    // Deep blue
                        glm::vec3 horizon(0.7f, 0.8f, 0.95f);  // Light blue
                        float t = std::pow(elevation, 0.5f);
                        skyColor = glm::mix(horizon, zenith, t);
                    } else {
                        // Below horizon: ground reflection
                        glm::vec3 ground(0.3f, 0.25f, 0.2f);   // Brown/gray
                        glm::vec3 horizon(0.7f, 0.8f, 0.95f);  // Light blue
                        float t = std::min(1.0f, -elevation * 4.0f);
                        skyColor = glm::mix(horizon, ground, t);
                    }

                    size_t idx = (y * kEnvMapSize + x) * 4;
                    faceData[idx + 0] = static_cast<uint8_t>(std::clamp(skyColor.r * 255.0f, 0.0f, 255.0f));
                    faceData[idx + 1] = static_cast<uint8_t>(std::clamp(skyColor.g * 255.0f, 0.0f, 255.0f));
                    faceData[idx + 2] = static_cast<uint8_t>(std::clamp(skyColor.b * 255.0f, 0.0f, 255.0f));
                    faceData[idx + 3] = 255;
                }
            }

            // Upload this face
            WGPUTexelCopyBufferLayout layout = {};
            layout.bytesPerRow = kEnvMapSize * 4;
            layout.rowsPerImage = kEnvMapSize;

            WGPUTexelCopyTextureInfo dest = {};
            dest.texture = envCubemap_;
            dest.mipLevel = 0;
            dest.origin = {0, 0, static_cast<uint32_t>(face)};

            WGPUExtent3D extent = {kEnvMapSize, kEnvMapSize, 1};
            wgpuQueueWriteTexture(ctx_.queue(), &dest, faceData.data(), faceData.size(), &layout, &extent);
        }
    }

    void releaseSSRResources() {
        if (ssrBindGroup_) { wgpuBindGroupRelease(ssrBindGroup_); ssrBindGroup_ = nullptr; }
        if (ssrBindGroupLayout_) { wgpuBindGroupLayoutRelease(ssrBindGroupLayout_); ssrBindGroupLayout_ = nullptr; }
        if (ssrPipeline_) { wgpuComputePipelineRelease(ssrPipeline_); ssrPipeline_ = nullptr; }
        if (ssrTexture_) { wgpuTextureRelease(ssrTexture_); ssrTexture_ = nullptr; }
        if (ssrTextureView_) { wgpuTextureViewRelease(ssrTextureView_); ssrTextureView_ = nullptr; }
        if (ssrUniformBuffer_) { wgpuBufferRelease(ssrUniformBuffer_); ssrUniformBuffer_ = nullptr; }
    }

    void releaseHiZResources() {
        for (auto& buf : hiZUniformBuffers_) {
            if (buf) wgpuBufferRelease(buf);
        }
        hiZUniformBuffers_.clear();
        for (auto& bindGroup : hiZDownsampleBindGroups_) {
            if (bindGroup) wgpuBindGroupRelease(bindGroup);
        }
        hiZDownsampleBindGroups_.clear();
        if (hiZBindGroup_) { wgpuBindGroupRelease(hiZBindGroup_); hiZBindGroup_ = nullptr; }
        if (hiZCopyBindGroupLayout_) { wgpuBindGroupLayoutRelease(hiZCopyBindGroupLayout_); hiZCopyBindGroupLayout_ = nullptr; }
        if (hiZBindGroupLayout_) { wgpuBindGroupLayoutRelease(hiZBindGroupLayout_); hiZBindGroupLayout_ = nullptr; }
        if (hiZCopyPipeline_) { wgpuComputePipelineRelease(hiZCopyPipeline_); hiZCopyPipeline_ = nullptr; }
        if (hiZPipeline_) { wgpuComputePipelineRelease(hiZPipeline_); hiZPipeline_ = nullptr; }
        for (auto& view : hiZMipViews_) {
            if (view) wgpuTextureViewRelease(view);
        }
        hiZMipViews_.clear();
        if (hiZTextureView_) { wgpuTextureViewRelease(hiZTextureView_); hiZTextureView_ = nullptr; }
        if (hiZTexture_) { wgpuTextureRelease(hiZTexture_); hiZTexture_ = nullptr; }
    }

    void createHiZResources() {
        WGPUDevice device = ctx_.device();

        // Calculate mip count based on screen dimensions
        uint32_t maxDim = std::max(textureWidth_, textureHeight_);
        hiZMipCount_ = static_cast<uint32_t>(std::floor(std::log2(static_cast<float>(maxDim)))) + 1;
        hiZMipCount_ = std::min(hiZMipCount_, kMaxHiZMipLevels);

        // Create Hi-Z texture with mip chain (R32Float for precise depth)
        WGPUTextureDescriptor hiZDesc = {};
        hiZDesc.size = {textureWidth_, textureHeight_, 1};
        hiZDesc.format = WGPUTextureFormat_R32Float;
        hiZDesc.usage = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;
        hiZDesc.dimension = WGPUTextureDimension_2D;
        hiZDesc.mipLevelCount = hiZMipCount_;
        hiZDesc.sampleCount = 1;
        hiZTexture_ = wgpuDeviceCreateTexture(device, &hiZDesc);

        // Full texture view for sampling
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_R32Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.baseMipLevel = 0;
        viewDesc.mipLevelCount = hiZMipCount_;
        viewDesc.baseArrayLayer = 0;
        viewDesc.arrayLayerCount = 1;
        hiZTextureView_ = wgpuTextureCreateView(hiZTexture_, &viewDesc);

        // Per-mip views for writing (storage textures)
        hiZMipViews_.resize(hiZMipCount_);
        for (uint32_t i = 0; i < hiZMipCount_; i++) {
            WGPUTextureViewDescriptor mipViewDesc = {};
            mipViewDesc.format = WGPUTextureFormat_R32Float;
            mipViewDesc.dimension = WGPUTextureViewDimension_2D;
            mipViewDesc.baseMipLevel = i;
            mipViewDesc.mipLevelCount = 1;
            mipViewDesc.baseArrayLayer = 0;
            mipViewDesc.arrayLayerCount = 1;
            hiZMipViews_[i] = wgpuTextureCreateView(hiZTexture_, &mipViewDesc);
        }

        // Hi-Z compute shader for downsampling
        const char* hiZShaderSource = R"(
// Hi-Z depth pyramid generation
// Mip 0: copy from depth buffer
// Mip N: downsample from mip N-1, taking max (reverse-Z: further = larger value)

@group(0) @binding(0) var inputTex: texture_2d<f32>;
@group(0) @binding(1) var outputTex: texture_storage_2d<r32float, write>;

struct PushConstants {
    mipLevel: u32,
    inputWidth: u32,
    inputHeight: u32,
    padding: u32,
}
@group(0) @binding(2) var<uniform> params: PushConstants;

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    let outputSize = vec2u(params.inputWidth >> 1u, params.inputHeight >> 1u);
    if (globalId.x >= outputSize.x || globalId.y >= outputSize.y) {
        return;
    }

    // Sample 2x2 region from input
    let baseCoord = vec2i(globalId.xy) * 2;

    let d00 = textureLoad(inputTex, baseCoord + vec2i(0, 0), 0).r;
    let d10 = textureLoad(inputTex, baseCoord + vec2i(1, 0), 0).r;
    let d01 = textureLoad(inputTex, baseCoord + vec2i(0, 1), 0).r;
    let d11 = textureLoad(inputTex, baseCoord + vec2i(1, 1), 0).r;

    // Take max for reverse-Z (further geometry has larger depth value)
    let maxDepth = max(max(d00, d10), max(d01, d11));

    textureStore(outputTex, vec2i(globalId.xy), vec4f(maxDepth, 0.0, 0.0, 1.0));
}
)";

        // Shader for copying depth buffer to mip 0
        const char* hiZCopyShaderSource = R"(
// Copy depth buffer to Hi-Z mip 0

@group(0) @binding(0) var depthTex: texture_depth_2d;
@group(0) @binding(1) var outputTex: texture_storage_2d<r32float, write>;

struct PushConstants {
    mipLevel: u32,
    inputWidth: u32,
    inputHeight: u32,
    padding: u32,
}
@group(0) @binding(2) var<uniform> params: PushConstants;

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    if (globalId.x >= params.inputWidth || globalId.y >= params.inputHeight) {
        return;
    }

    let depth = textureLoad(depthTex, vec2i(globalId.xy), 0);
    textureStore(outputTex, vec2i(globalId.xy), vec4f(depth, 0.0, 0.0, 1.0));
}
)";

        // Create shader modules
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;

        wgslSource.code = toStringView(hiZCopyShaderSource);
        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule copyShaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        wgslSource.code = toStringView(hiZShaderSource);
        WGPUShaderModule downsampleShaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for copy (depth texture input)
        WGPUBindGroupLayoutEntry copyLayoutEntries[3] = {};
        copyLayoutEntries[0].binding = 0;
        copyLayoutEntries[0].visibility = WGPUShaderStage_Compute;
        copyLayoutEntries[0].texture.sampleType = WGPUTextureSampleType_Depth;
        copyLayoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        copyLayoutEntries[1].binding = 1;
        copyLayoutEntries[1].visibility = WGPUShaderStage_Compute;
        copyLayoutEntries[1].storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        copyLayoutEntries[1].storageTexture.format = WGPUTextureFormat_R32Float;
        copyLayoutEntries[1].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        copyLayoutEntries[2].binding = 2;
        copyLayoutEntries[2].visibility = WGPUShaderStage_Compute;
        copyLayoutEntries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor copyLayoutDesc = {};
        copyLayoutDesc.entryCount = 3;
        copyLayoutDesc.entries = copyLayoutEntries;
        hiZCopyBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &copyLayoutDesc);

        // Bind group layout for downsample (float texture input)
        WGPUBindGroupLayoutEntry dsLayoutEntries[3] = {};
        dsLayoutEntries[0].binding = 0;
        dsLayoutEntries[0].visibility = WGPUShaderStage_Compute;
        dsLayoutEntries[0].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        dsLayoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        dsLayoutEntries[1].binding = 1;
        dsLayoutEntries[1].visibility = WGPUShaderStage_Compute;
        dsLayoutEntries[1].storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        dsLayoutEntries[1].storageTexture.format = WGPUTextureFormat_R32Float;
        dsLayoutEntries[1].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        dsLayoutEntries[2].binding = 2;
        dsLayoutEntries[2].visibility = WGPUShaderStage_Compute;
        dsLayoutEntries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor dsLayoutDesc = {};
        dsLayoutDesc.entryCount = 3;
        dsLayoutDesc.entries = dsLayoutEntries;
        hiZBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &dsLayoutDesc);

        // Create pipelines
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &hiZCopyBindGroupLayout_;
        WGPUPipelineLayout copyPipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        pipelineLayoutDesc.bindGroupLayouts = &hiZBindGroupLayout_;
        WGPUPipelineLayout dsPipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUComputePipelineDescriptor copyPipelineDesc = {};
        copyPipelineDesc.layout = copyPipelineLayout;
        copyPipelineDesc.compute.module = copyShaderModule;
        copyPipelineDesc.compute.entryPoint = toStringView("main");
        hiZCopyPipeline_ = wgpuDeviceCreateComputePipeline(device, &copyPipelineDesc);

        WGPUComputePipelineDescriptor dsPipelineDesc = {};
        dsPipelineDesc.layout = dsPipelineLayout;
        dsPipelineDesc.compute.module = downsampleShaderModule;
        dsPipelineDesc.compute.entryPoint = toStringView("main");
        hiZPipeline_ = wgpuDeviceCreateComputePipeline(device, &dsPipelineDesc);

        // Create uniform buffers for each mip level (stored for bind group references)
        hiZUniformBuffers_.resize(hiZMipCount_);
        for (uint32_t i = 0; i < hiZMipCount_; i++) {
            WGPUBufferDescriptor bufDesc = {};
            bufDesc.size = 16;  // 4 u32s
            bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
            hiZUniformBuffers_[i] = wgpuDeviceCreateBuffer(device, &bufDesc);

            // Write params
            uint32_t mipWidth = std::max(1u, textureWidth_ >> i);
            uint32_t mipHeight = std::max(1u, textureHeight_ >> i);
            uint32_t params[4] = {i, mipWidth, mipHeight, 0};
            wgpuQueueWriteBuffer(ctx_.queue(), hiZUniformBuffers_[i], 0, params, sizeof(params));
        }

        // Create bind group for mip 0 (copy from depth)
        // Need depth-only view
        WGPUTextureViewDescriptor depthOnlyViewDesc = {};
        depthOnlyViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthOnlyViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthOnlyViewDesc.aspect = WGPUTextureAspect_DepthOnly;
        depthOnlyViewDesc.baseMipLevel = 0;
        depthOnlyViewDesc.mipLevelCount = 1;
        depthOnlyViewDesc.baseArrayLayer = 0;
        depthOnlyViewDesc.arrayLayerCount = 1;
        WGPUTextureView depthOnlyView = wgpuTextureCreateView(gBufferDepthStencil_, &depthOnlyViewDesc);

        WGPUBindGroupEntry copyEntries[3] = {};
        copyEntries[0].binding = 0;
        copyEntries[0].textureView = depthOnlyView;
        copyEntries[1].binding = 1;
        copyEntries[1].textureView = hiZMipViews_[0];
        copyEntries[2].binding = 2;
        copyEntries[2].buffer = hiZUniformBuffers_[0];
        copyEntries[2].size = 16;

        WGPUBindGroupDescriptor copyBindGroupDesc = {};
        copyBindGroupDesc.layout = hiZCopyBindGroupLayout_;
        copyBindGroupDesc.entryCount = 3;
        copyBindGroupDesc.entries = copyEntries;
        hiZBindGroup_ = wgpuDeviceCreateBindGroup(device, &copyBindGroupDesc);

        // Create bind groups for downsample passes (mip 1+)
        hiZDownsampleBindGroups_.resize(hiZMipCount_ - 1);
        for (uint32_t i = 1; i < hiZMipCount_; i++) {
            WGPUBindGroupEntry dsEntries[3] = {};
            dsEntries[0].binding = 0;
            dsEntries[0].textureView = hiZMipViews_[i - 1];  // Read from previous mip
            dsEntries[1].binding = 1;
            dsEntries[1].textureView = hiZMipViews_[i];       // Write to current mip
            dsEntries[2].binding = 2;
            dsEntries[2].buffer = hiZUniformBuffers_[i];
            dsEntries[2].size = 16;

            WGPUBindGroupDescriptor dsBindGroupDesc = {};
            dsBindGroupDesc.layout = hiZBindGroupLayout_;
            dsBindGroupDesc.entryCount = 3;
            dsBindGroupDesc.entries = dsEntries;
            hiZDownsampleBindGroups_[i - 1] = wgpuDeviceCreateBindGroup(device, &dsBindGroupDesc);
        }

        // Cleanup temporary resources
        wgpuPipelineLayoutRelease(copyPipelineLayout);
        wgpuPipelineLayoutRelease(dsPipelineLayout);
        wgpuTextureViewRelease(depthOnlyView);
        wgpuShaderModuleRelease(copyShaderModule);
        wgpuShaderModuleRelease(downsampleShaderModule);
    }

    void generateHiZ() {
        if (!hiZEnabled_ || !hiZCopyPipeline_ || hiZMipCount_ == 0) return;

        WGPUDevice device = ctx_.device();
        WGPUQueue queue = ctx_.queue();

        WGPUCommandEncoderDescriptor encoderDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &encoderDesc);

        // Pass 0: Copy depth buffer to Hi-Z mip 0
        {
            WGPUComputePassDescriptor passDesc = {};
            WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(encoder, &passDesc);
            wgpuComputePassEncoderSetPipeline(computePass, hiZCopyPipeline_);
            wgpuComputePassEncoderSetBindGroup(computePass, 0, hiZBindGroup_, 0, nullptr);

            uint32_t groupsX = (textureWidth_ + 7) / 8;
            uint32_t groupsY = (textureHeight_ + 7) / 8;
            wgpuComputePassEncoderDispatchWorkgroups(computePass, groupsX, groupsY, 1);
            wgpuComputePassEncoderEnd(computePass);
            wgpuComputePassEncoderRelease(computePass);
        }

        // Passes 1+: Downsample each mip level
        for (uint32_t mip = 1; mip < hiZMipCount_; mip++) {
            WGPUComputePassDescriptor passDesc = {};
            WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(encoder, &passDesc);
            wgpuComputePassEncoderSetPipeline(computePass, hiZPipeline_);
            wgpuComputePassEncoderSetBindGroup(computePass, 0, hiZDownsampleBindGroups_[mip - 1], 0, nullptr);

            uint32_t mipWidth = std::max(1u, textureWidth_ >> mip);
            uint32_t mipHeight = std::max(1u, textureHeight_ >> mip);
            uint32_t groupsX = (mipWidth + 7) / 8;
            uint32_t groupsY = (mipHeight + 7) / 8;
            wgpuComputePassEncoderDispatchWorkgroups(computePass, groupsX, groupsY, 1);
            wgpuComputePassEncoderEnd(computePass);
            wgpuComputePassEncoderRelease(computePass);
        }

        WGPUCommandBufferDescriptor cmdDesc = {};
        WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdDesc);
        wgpuQueueSubmit(queue, 1, &cmdBuffer);

        wgpuCommandBufferRelease(cmdBuffer);
        wgpuCommandEncoderRelease(encoder);
    }

    void createSSRResources() {
        WGPUDevice device = ctx_.device();

        // SSR output texture (RGBA16F for HDR reflections)
        WGPUTextureDescriptor ssrDesc = {};
        ssrDesc.size = {textureWidth_, textureHeight_, 1};
        ssrDesc.format = WGPUTextureFormat_RGBA16Float;
        ssrDesc.usage = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;
        ssrDesc.dimension = WGPUTextureDimension_2D;
        ssrDesc.mipLevelCount = 1;
        ssrDesc.sampleCount = 1;
        ssrTexture_ = wgpuDeviceCreateTexture(device, &ssrDesc);
        ssrTextureView_ = wgpuTextureCreateView(ssrTexture_, nullptr);

        // SSR uniform buffer (4 mat4x4 + vec4 + misc = 304 bytes, round up to 320)
        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = 320;
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        ssrUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);

        // SSR compute shader
        const char* shaderSource = R"(
struct SSRUniforms {
    invProj: mat4x4f,
    invView: mat4x4f,
    proj: mat4x4f,
    view: mat4x4f,
    camPos: vec4f,
    screenSize: vec2f,
    maxDistance: f32,
    thickness: f32,
    maxSteps: i32,
    fadeStart: f32,
    padding: vec2f,
}

@group(0) @binding(0) var<uniform> uniforms: SSRUniforms;
@group(0) @binding(1) var gBufferNormal: texture_2d<f32>;
@group(0) @binding(2) var gBufferDepth: texture_depth_2d;
@group(0) @binding(3) var colorBuffer: texture_2d<f32>;
@group(0) @binding(4) var outputTex: texture_storage_2d<rgba16float, write>;
@group(0) @binding(5) var texSampler: sampler;

// Octahedral decode - must match the G-buffer encoding (same as lighting/SSAO)
fn decodeNormal(encoded: vec2f) -> vec3f {
    var n = vec3f(encoded.xy, 1.0 - abs(encoded.x) - abs(encoded.y));
    if (n.z < 0.0) {
        n = vec3f(
            (1.0 - abs(n.y)) * select(-1.0, 1.0, n.x >= 0.0),
            (1.0 - abs(n.x)) * select(-1.0, 1.0, n.y >= 0.0),
            n.z
        );
    }
    return normalize(n);
}

fn getViewPos(uv: vec2f, depth: f32) -> vec3f {
    let ndc = vec4f(uv * 2.0 - 1.0, depth, 1.0);
    let clipPos = vec4f(ndc.x, -ndc.y, ndc.z, 1.0);
    let viewPos = uniforms.invProj * clipPos;
    return viewPos.xyz / viewPos.w;
}

fn projectToScreen(viewPos: vec3f) -> vec3f {
    let clipPos = uniforms.proj * vec4f(viewPos, 1.0);
    let ndc = clipPos.xyz / clipPos.w;
    return vec3f((ndc.x + 1.0) * 0.5, (1.0 - ndc.y) * 0.5, ndc.z);
}

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    let screenSize = vec2u(u32(uniforms.screenSize.x), u32(uniforms.screenSize.y));
    if (globalId.x >= screenSize.x || globalId.y >= screenSize.y) {
        return;
    }

    let texCoord = vec2i(globalId.xy);
    let uv = (vec2f(globalId.xy) + 0.5) / uniforms.screenSize;

    // Sample G-buffer
    let normalData = textureLoad(gBufferNormal, texCoord, 0);
    let depth = textureLoad(gBufferDepth, texCoord, 0);

    // Skip sky pixels
    if (depth >= 1.0) {
        textureStore(outputTex, texCoord, vec4f(0.0));
        return;
    }

    let normal = decodeNormal(normalData.xy);
    let metallic = normalData.z;
    let roughness = normalData.w;

    // Skip non-reflective surfaces (high roughness or non-metallic)
    let reflectivity = (1.0 - roughness) * max(metallic, 0.04);
    if (reflectivity < 0.01) {
        textureStore(outputTex, texCoord, vec4f(0.0));
        return;
    }

    // Get view space position and compute reflection direction
    let viewPos = getViewPos(uv, depth);
    let viewNormal = (uniforms.view * vec4f(normal, 0.0)).xyz;
    let viewDir = normalize(viewPos);
    let reflectDir = reflect(viewDir, viewNormal);

    // Ray march in view space
    let stepSize = uniforms.maxDistance / f32(uniforms.maxSteps);
    var rayPos = viewPos + reflectDir * 0.05;  // Start slightly off surface

    var hitColor = vec4f(0.0);
    var hitFound = false;
    var marchDistance = 0.0;

    for (var i = 0; i < uniforms.maxSteps; i++) {
        rayPos += reflectDir * stepSize;
        marchDistance += stepSize;

        // Project to screen space
        let screenPos = projectToScreen(rayPos);

        // Check bounds
        if (screenPos.x < 0.0 || screenPos.x > 1.0 || screenPos.y < 0.0 || screenPos.y > 1.0) {
            break;
        }

        // Sample depth at this screen position
        let sampleCoord = vec2i(screenPos.xy * uniforms.screenSize);
        let sampleDepth = textureLoad(gBufferDepth, sampleCoord, 0);

        // Get view space depth of the scene at this pixel
        let sceneViewPos = getViewPos(screenPos.xy, sampleDepth);
        // View space looks down -Z: the ray is behind the surface when it is further
        // away (more negative z) than the scene depth at that pixel
        let depthDiff = sceneViewPos.z - rayPos.z;

        // Check for intersection (ray is behind scene geometry)
        if (depthDiff > 0.0 && depthDiff < uniforms.thickness) {
            // Hit found - sample color
            let sampleUV = screenPos.xy;
            hitColor = textureSampleLevel(colorBuffer, texSampler, sampleUV, 0.0);

            // Fade based on distance
            let fadeFactor = 1.0 - smoothstep(uniforms.fadeStart * uniforms.maxDistance, uniforms.maxDistance, marchDistance);

            // Fade at screen edges
            let edgeFade = 1.0 - pow(max(abs(screenPos.x - 0.5), abs(screenPos.y - 0.5)) * 2.0, 2.0);

            hitColor = vec4f(hitColor.rgb, fadeFactor * edgeFade * reflectivity);
            hitFound = true;
            break;
        }

        // Early out if we've gone too far
        if (marchDistance > uniforms.maxDistance) {
            break;
        }
    }

    textureStore(outputTex, texCoord, hitColor);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[6] = {};

        // Uniforms
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Compute;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        // G-buffer normal
        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Compute;
        layoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        // G-buffer depth
        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Compute;
        layoutEntries[2].texture.sampleType = WGPUTextureSampleType_Depth;
        layoutEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Color buffer (lighting output)
        layoutEntries[3].binding = 3;
        layoutEntries[3].visibility = WGPUShaderStage_Compute;
        layoutEntries[3].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Output texture (storage)
        layoutEntries[4].binding = 4;
        layoutEntries[4].visibility = WGPUShaderStage_Compute;
        layoutEntries[4].storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        layoutEntries[4].storageTexture.format = WGPUTextureFormat_RGBA16Float;
        layoutEntries[4].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        // Sampler
        layoutEntries[5].binding = 5;
        layoutEntries[5].visibility = WGPUShaderStage_Compute;
        layoutEntries[5].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 6;
        layoutDesc.entries = layoutEntries;
        ssrBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        // Pipeline
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &ssrBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.compute.module = shaderModule;
        pipelineDesc.compute.entryPoint = toStringView("main");
        ssrPipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        // Depth-only view for sampling
        WGPUTextureViewDescriptor depthOnlyViewDesc = {};
        depthOnlyViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthOnlyViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthOnlyViewDesc.mipLevelCount = 1;
        depthOnlyViewDesc.arrayLayerCount = 1;
        depthOnlyViewDesc.aspect = WGPUTextureAspect_DepthOnly;
        WGPUTextureView depthOnlyView = wgpuTextureCreateView(gBufferDepthStencil_, &depthOnlyViewDesc);

        // Bind group
        WGPUBindGroupEntry bindEntries[6] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = ssrUniformBuffer_;
        bindEntries[0].size = 320;

        bindEntries[1].binding = 1;
        bindEntries[1].textureView = gBufferNormalMetallicView_;

        bindEntries[2].binding = 2;
        bindEntries[2].textureView = depthOnlyView;

        bindEntries[3].binding = 3;
        bindEntries[3].textureView = outputTextureView_;  // Lighting output

        bindEntries[4].binding = 4;
        bindEntries[4].textureView = ssrTextureView_;

        bindEntries[5].binding = 5;
        bindEntries[5].sampler = sampler_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = ssrBindGroupLayout_;
        bindGroupDesc.entryCount = 6;
        bindGroupDesc.entries = bindEntries;
        ssrBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuTextureViewRelease(depthOnlyView);
        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void renderSSRPass(const glm::mat4& view, const glm::mat4& proj) {
        if (!ssrEnabled_) return;

        WGPUDevice device = ctx_.device();

        // Update SSR uniforms
        struct SSRUniforms {
            float invProj[16];
            float invView[16];
            float proj[16];
            float view[16];
            float camPos[4];
            float screenSize[2];
            float maxDistance;
            float thickness;
            int maxSteps;
            float fadeStart;
            float padding[2];
        } uniforms;

        glm::mat4 invProj = glm::inverse(proj);
        glm::mat4 invView = glm::inverse(view);
        memcpy(uniforms.invProj, glm::value_ptr(invProj), 64);
        memcpy(uniforms.invView, glm::value_ptr(invView), 64);
        memcpy(uniforms.proj, glm::value_ptr(proj), 64);
        memcpy(uniforms.view, glm::value_ptr(view), 64);

        glm::vec3 camPos = glm::vec3(invView[3]);
        uniforms.camPos[0] = camPos.x;
        uniforms.camPos[1] = camPos.y;
        uniforms.camPos[2] = camPos.z;
        uniforms.camPos[3] = 1.0f;

        uniforms.screenSize[0] = static_cast<float>(textureWidth_);
        uniforms.screenSize[1] = static_cast<float>(textureHeight_);
        uniforms.maxDistance = ssrMaxDistance_;
        uniforms.thickness = ssrThickness_;
        uniforms.maxSteps = ssrMaxSteps_;
        uniforms.fadeStart = ssrFadeStart_;

        wgpuQueueWriteBuffer(ctx_.queue(), ssrUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Dispatch compute
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(commandEncoder, nullptr);

        wgpuComputePassEncoderSetPipeline(computePass, ssrPipeline_);
        wgpuComputePassEncoderSetBindGroup(computePass, 0, ssrBindGroup_, 0, nullptr);

        uint32_t workgroupsX = (textureWidth_ + 7) / 8;
        uint32_t workgroupsY = (textureHeight_ + 7) / 8;
        wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);

        wgpuComputePassEncoderEnd(computePass);
        wgpuComputePassEncoderRelease(computePass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    // Halton sequence for TAA jitter
    float halton(int index, int base) {
        float result = 0.0f;
        float f = 1.0f / static_cast<float>(base);
        int i = index;
        while (i > 0) {
            result += f * static_cast<float>(i % base);
            i = i / base;
            f = f / static_cast<float>(base);
        }
        return result;
    }

    glm::vec2 getTAAJitter() {
        // Halton(2,3) sequence for sub-pixel jitter
        float jitterX = halton(taaJitterIndex_ + 1, 2) - 0.5f;
        float jitterY = halton(taaJitterIndex_ + 1, 3) - 0.5f;
        return glm::vec2(jitterX, jitterY);
    }

    glm::mat4 applyJitter(const glm::mat4& proj) {
        if (!taaEnabled_) return proj;

        glm::vec2 jitter = getTAAJitter();
        // Convert to clip space (-1 to 1) and scale by pixel size
        float jitterX = (2.0f * jitter.x) / static_cast<float>(textureWidth_);
        float jitterY = (2.0f * jitter.y) / static_cast<float>(textureHeight_);

        glm::mat4 jitteredProj = proj;
        jitteredProj[2][0] += jitterX;
        jitteredProj[2][1] += jitterY;
        return jitteredProj;
    }

    void releaseTAAResources() {
        for (int i = 0; i < 2; i++) {
            if (taaBindGroup_[i]) { wgpuBindGroupRelease(taaBindGroup_[i]); taaBindGroup_[i] = nullptr; }
            if (taaHistoryTexture_[i]) { wgpuTextureRelease(taaHistoryTexture_[i]); taaHistoryTexture_[i] = nullptr; }
            if (taaHistoryView_[i]) { wgpuTextureViewRelease(taaHistoryView_[i]); taaHistoryView_[i] = nullptr; }
        }
        if (taaBindGroupLayout_) { wgpuBindGroupLayoutRelease(taaBindGroupLayout_); taaBindGroupLayout_ = nullptr; }
        if (taaPipeline_) { wgpuComputePipelineRelease(taaPipeline_); taaPipeline_ = nullptr; }
        if (velocityTexture_) { wgpuTextureRelease(velocityTexture_); velocityTexture_ = nullptr; }
        if (velocityTextureView_) { wgpuTextureViewRelease(velocityTextureView_); velocityTextureView_ = nullptr; }
        if (taaUniformBuffer_) { wgpuBufferRelease(taaUniformBuffer_); taaUniformBuffer_ = nullptr; }
        for (int i = 0; i < 2; i++) {
            if (taaBlitBindGroup_[i]) { wgpuBindGroupRelease(taaBlitBindGroup_[i]); taaBlitBindGroup_[i] = nullptr; }
        }
        taaFirstFrame_ = true;  // Reset for recreate
    }

    void createTAAResources() {
        WGPUDevice device = ctx_.device();

        // History textures (ping-pong)
        for (int i = 0; i < 2; i++) {
            WGPUTextureDescriptor histDesc = {};
            histDesc.size = {textureWidth_, textureHeight_, 1};
            histDesc.format = WGPUTextureFormat_RGBA16Float;
            histDesc.usage = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
            histDesc.dimension = WGPUTextureDimension_2D;
            histDesc.mipLevelCount = 1;
            histDesc.sampleCount = 1;
            taaHistoryTexture_[i] = wgpuDeviceCreateTexture(device, &histDesc);
            taaHistoryView_[i] = wgpuTextureCreateView(taaHistoryTexture_[i], nullptr);
        }

        // Velocity buffer (RG16F for motion vectors)
        WGPUTextureDescriptor velDesc = {};
        velDesc.size = {textureWidth_, textureHeight_, 1};
        velDesc.format = WGPUTextureFormat_RG16Float;
        velDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        velDesc.dimension = WGPUTextureDimension_2D;
        velDesc.mipLevelCount = 1;
        velDesc.sampleCount = 1;
        velocityTexture_ = wgpuDeviceCreateTexture(device, &velDesc);
        velocityTextureView_ = wgpuTextureCreateView(velocityTexture_, nullptr);

        // TAA uniform buffer
        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = 64;
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        taaUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);

        // TAA compute shader (includes SSR compositing)
        const char* shaderSource = R"(
struct TAAUniforms {
    screenSize: vec2f,
    blendFactor: f32,
    firstFrame: i32,
    ssrWeight: f32,   // 0 when SSR is disabled (its texture would be stale)
}

@group(0) @binding(0) var<uniform> uniforms: TAAUniforms;
@group(0) @binding(1) var lightingTex: texture_2d<f32>;
@group(0) @binding(2) var historyFrame: texture_2d<f32>;
@group(0) @binding(3) var velocityTex: texture_2d<f32>;
@group(0) @binding(4) var outputTex: texture_storage_2d<rgba16float, write>;
@group(0) @binding(5) var texSampler: sampler;
@group(0) @binding(6) var ssrTex: texture_2d<f32>;

// RGB to YCoCg conversion for better color clamping
fn RGBToYCoCg(rgb: vec3f) -> vec3f {
    return vec3f(
        0.25 * rgb.r + 0.5 * rgb.g + 0.25 * rgb.b,
        0.5 * rgb.r - 0.5 * rgb.b,
        -0.25 * rgb.r + 0.5 * rgb.g - 0.25 * rgb.b
    );
}

fn YCoCgToRGB(ycocg: vec3f) -> vec3f {
    return vec3f(
        ycocg.x + ycocg.y - ycocg.z,
        ycocg.x + ycocg.z,
        ycocg.x - ycocg.y - ycocg.z
    );
}

// Reversible tonemap (Karis) so HDR highlights don't dominate the clamp/blend
fn tonemapTAA(c: vec3f) -> vec3f { return c / (1.0 + max(c.r, max(c.g, c.b))); }
fn untonemapTAA(c: vec3f) -> vec3f { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-4); }

fn currentAt(coord: vec2i) -> vec3f {
    let lighting = textureLoad(lightingTex, coord, 0).rgb;
    let ssr = textureLoad(ssrTex, coord, 0);
    return tonemapTAA(mix(lighting, ssr.rgb, ssr.a * uniforms.ssrWeight));
}

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    let screenSize = vec2u(u32(uniforms.screenSize.x), u32(uniforms.screenSize.y));
    if (globalId.x >= screenSize.x || globalId.y >= screenSize.y) {
        return;
    }

    let texCoord = vec2i(globalId.xy);
    let uv = (vec2f(globalId.xy) + 0.5) / uniforms.screenSize;
    let maxCoord = vec2i(screenSize) - 1;

    // Current frame (lighting + SSR) and its 3x3 neighbourhood bounds in YCoCg
    let current = currentAt(texCoord);
    var minC = RGBToYCoCg(current);
    var maxC = minC;
    for (var dy = -1; dy <= 1; dy++) {
        for (var dx = -1; dx <= 1; dx++) {
            let c = RGBToYCoCg(currentAt(clamp(texCoord + vec2i(dx, dy), vec2i(0), maxCoord)));
            minC = min(minC, c);
            maxC = max(maxC, c);
        }
    }

    // Reproject: velocity is in UV units (current - previous)
    let velocity = textureLoad(velocityTex, texCoord, 0).xy;
    let historyUV = uv - velocity;

    var result = current;
    let historyValid = all(historyUV >= vec2f(0.0)) && all(historyUV <= vec2f(1.0));
    if (uniforms.firstFrame == 0 && historyValid) {
        // History is stored un-tonemapped (HDR); bilinear reprojection
        let history = tonemapTAA(textureSampleLevel(historyFrame, texSampler, historyUV, 0.0).rgb);
        let clampedHistory = YCoCgToRGB(clamp(RGBToYCoCg(history), minC, maxC));
        result = mix(clampedHistory, current, uniforms.blendFactor);
    }

    textureStore(outputTex, texCoord, vec4f(untonemapTAA(result), 1.0));
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[7] = {};

        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Compute;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Compute;
        layoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Compute;
        layoutEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[3].binding = 3;
        layoutEntries[3].visibility = WGPUShaderStage_Compute;
        layoutEntries[3].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[4].binding = 4;
        layoutEntries[4].visibility = WGPUShaderStage_Compute;
        layoutEntries[4].storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        layoutEntries[4].storageTexture.format = WGPUTextureFormat_RGBA16Float;
        layoutEntries[4].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[5].binding = 5;
        layoutEntries[5].visibility = WGPUShaderStage_Compute;
        layoutEntries[5].sampler.type = WGPUSamplerBindingType_Filtering;

        layoutEntries[6].binding = 6;
        layoutEntries[6].visibility = WGPUShaderStage_Compute;
        layoutEntries[6].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[6].texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 7;
        layoutDesc.entries = layoutEntries;
        taaBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        // Pipeline
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &taaBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.compute.module = shaderModule;
        pipelineDesc.compute.entryPoint = toStringView("main");
        taaPipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        // Create bind groups for both history directions
        for (int i = 0; i < 2; i++) {
            WGPUBindGroupEntry bindEntries[7] = {};

            bindEntries[0].binding = 0;
            bindEntries[0].buffer = taaUniformBuffer_;
            bindEntries[0].size = 64;

            bindEntries[1].binding = 1;
            bindEntries[1].textureView = outputTextureView_;  // Lighting output

            bindEntries[2].binding = 2;
            bindEntries[2].textureView = taaHistoryView_[i];  // Read from history[i]

            bindEntries[3].binding = 3;
            bindEntries[3].textureView = velocityTextureView_;

            bindEntries[4].binding = 4;
            bindEntries[4].textureView = taaHistoryView_[1-i];  // Write to history[1-i]

            bindEntries[5].binding = 5;
            bindEntries[5].sampler = blitSampler_;  // linear + clamp for history reprojection

            bindEntries[6].binding = 6;
            bindEntries[6].textureView = ssrTextureView_;  // SSR texture

            WGPUBindGroupDescriptor bindGroupDesc = {};
            bindGroupDesc.layout = taaBindGroupLayout_;
            bindGroupDesc.entryCount = 7;
            bindGroupDesc.entries = bindEntries;
            taaBindGroup_[i] = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);
        }

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);

        // Create blit bind groups for TAA output (one for each history buffer)
        // Since TAA already composites SSR, we need the blit to just pass through
        // We reuse the blitBindGroupLayout_ which expects: texture, sampler, SSR texture
        // For SSR binding, we use ssrTextureView_ but the blend won't matter since
        // the TAA output already has SSR baked in. However, to avoid double-compositing,
        // we should ideally use a texture with alpha=0. For simplicity, we create
        // the bind groups assuming SSR alpha will be used correctly by the TAA composite.

        // Create a small dummy texture with alpha=0 to avoid SSR double-compositing
        WGPUTextureDescriptor dummyDesc = {};
        dummyDesc.size = {1, 1, 1};
        dummyDesc.format = WGPUTextureFormat_RGBA16Float;
        dummyDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        dummyDesc.dimension = WGPUTextureDimension_2D;
        dummyDesc.mipLevelCount = 1;
        dummyDesc.sampleCount = 1;
        WGPUTexture dummyTexture = wgpuDeviceCreateTexture(device, &dummyDesc);
        WGPUTextureView dummyView = wgpuTextureCreateView(dummyTexture, nullptr);

        // Initialize dummy texture to zero (alpha=0 means no SSR contribution)
        float zeroData[4] = {0, 0, 0, 0};
        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = dummyTexture;
        destInfo.mipLevel = 0;
        destInfo.origin = {0, 0, 0};
        destInfo.aspect = WGPUTextureAspect_All;
        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = 8;  // 4 floats * 2 bytes each for RGBA16Float
        dataLayout.rowsPerImage = 1;
        WGPUExtent3D writeSize = {1, 1, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destInfo, zeroData, sizeof(zeroData), &dataLayout, &writeSize);

        // Create TAA blit bind groups using shared blitSampler_
        for (int i = 0; i < 2; i++) {
            WGPUBindGroupEntry blitEntries[5] = {};
            blitEntries[0].binding = 0;
            blitEntries[0].textureView = taaHistoryView_[i];  // TAA output (already has SSR)

            blitEntries[1].binding = 1;
            blitEntries[1].sampler = blitSampler_;

            blitEntries[2].binding = 2;
            blitEntries[2].textureView = dummyView;  // Alpha=0, won't affect final color

            blitEntries[3].binding = 3;
            blitEntries[3].textureView = dummyView;  // Bloom placeholder (will be updated when bloom ready)

            blitEntries[4].binding = 4;
            blitEntries[4].buffer = blitUniformBuffer_;
            blitEntries[4].size = 32;

            WGPUBindGroupDescriptor blitBindDesc = {};
            blitBindDesc.layout = blitBindGroupLayout_;
            blitBindDesc.entryCount = 5;
            blitBindDesc.entries = blitEntries;
            taaBlitBindGroup_[i] = wgpuDeviceCreateBindGroup(device, &blitBindDesc);
        }

        // Clean up temporary resources (bind groups hold references)
        wgpuTextureViewRelease(dummyView);
        wgpuTextureRelease(dummyTexture);
    }

    void renderTAAPass() {
        if (!taaEnabled_) return;

        WGPUDevice device = ctx_.device();

        // Update TAA uniforms
        struct TAAUniforms {
            float screenSize[2];
            float blendFactor;
            int firstFrame;
            float ssrWeight;
            float padding[3];
        } uniforms = {};

        uniforms.screenSize[0] = static_cast<float>(textureWidth_);
        uniforms.screenSize[1] = static_cast<float>(textureHeight_);
        uniforms.blendFactor = taaBlendFactor_;
        uniforms.firstFrame = taaFirstFrame_ ? 1 : 0;
        uniforms.ssrWeight = ssrEnabled_ ? 1.0f : 0.0f;

        wgpuQueueWriteBuffer(ctx_.queue(), taaUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Dispatch compute
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(commandEncoder, nullptr);

        wgpuComputePassEncoderSetPipeline(computePass, taaPipeline_);
        wgpuComputePassEncoderSetBindGroup(computePass, 0, taaBindGroup_[taaHistoryIndex_], 0, nullptr);

        uint32_t workgroupsX = (textureWidth_ + 7) / 8;
        uint32_t workgroupsY = (textureHeight_ + 7) / 8;
        wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);

        wgpuComputePassEncoderEnd(computePass);
        wgpuComputePassEncoderRelease(computePass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);

        // Swap history buffers and advance jitter
        taaHistoryIndex_ = 1 - taaHistoryIndex_;
        taaJitterIndex_ = (taaJitterIndex_ + 1) % kTAAJitterSamples;
        taaFirstFrame_ = false;
    }

    void releaseBloomResources() {
        for (int i = 0; i < kBloomMipLevels; i++) {
            if (bloomDownsampleBindGroups_[i]) { wgpuBindGroupRelease(bloomDownsampleBindGroups_[i]); bloomDownsampleBindGroups_[i] = nullptr; }
            if (bloomBlurHBindGroups_[i]) { wgpuBindGroupRelease(bloomBlurHBindGroups_[i]); bloomBlurHBindGroups_[i] = nullptr; }
            if (bloomBlurVBindGroups_[i]) { wgpuBindGroupRelease(bloomBlurVBindGroups_[i]); bloomBlurVBindGroups_[i] = nullptr; }
            if (bloomUpsampleBindGroups_[i]) { wgpuBindGroupRelease(bloomUpsampleBindGroups_[i]); bloomUpsampleBindGroups_[i] = nullptr; }
            if (bloomTextures_[i]) { wgpuTextureRelease(bloomTextures_[i]); bloomTextures_[i] = nullptr; }
            if (bloomViews_[i]) { wgpuTextureViewRelease(bloomViews_[i]); bloomViews_[i] = nullptr; }
            if (bloomBlurTextures_[i]) { wgpuTextureRelease(bloomBlurTextures_[i]); bloomBlurTextures_[i] = nullptr; }
            if (bloomBlurViews_[i]) { wgpuTextureViewRelease(bloomBlurViews_[i]); bloomBlurViews_[i] = nullptr; }
        }
        if (bloomBindGroupLayout_) { wgpuBindGroupLayoutRelease(bloomBindGroupLayout_); bloomBindGroupLayout_ = nullptr; }
        if (bloomDownsamplePipeline_) { wgpuComputePipelineRelease(bloomDownsamplePipeline_); bloomDownsamplePipeline_ = nullptr; }
        if (bloomBlurPipeline_) { wgpuComputePipelineRelease(bloomBlurPipeline_); bloomBlurPipeline_ = nullptr; }
        if (bloomUpsamplePipeline_) { wgpuComputePipelineRelease(bloomUpsamplePipeline_); bloomUpsamplePipeline_ = nullptr; }
        if (bloomUniformBuffer_) { wgpuBufferRelease(bloomUniformBuffer_); bloomUniformBuffer_ = nullptr; }
        for (auto& bg : bloomSourceBindGroups_) {
            if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
        }
        if (bloomSampler_) { wgpuSamplerRelease(bloomSampler_); bloomSampler_ = nullptr; }
    }

    void createBloomResources() {
        WGPUDevice device = ctx_.device();

        // Create bloom mip chain textures
        uint32_t mipWidth = textureWidth_ / 2;
        uint32_t mipHeight = textureHeight_ / 2;

        for (int i = 0; i < kBloomMipLevels; i++) {
            WGPUTextureDescriptor texDesc = {};
            texDesc.size = {std::max(1u, mipWidth), std::max(1u, mipHeight), 1};
            texDesc.format = WGPUTextureFormat_RGBA16Float;
            texDesc.usage = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;
            texDesc.dimension = WGPUTextureDimension_2D;
            texDesc.mipLevelCount = 1;
            texDesc.sampleCount = 1;

            bloomTextures_[i] = wgpuDeviceCreateTexture(device, &texDesc);
            bloomViews_[i] = wgpuTextureCreateView(bloomTextures_[i], nullptr);

            bloomBlurTextures_[i] = wgpuDeviceCreateTexture(device, &texDesc);
            bloomBlurViews_[i] = wgpuTextureCreateView(bloomBlurTextures_[i], nullptr);

            mipWidth = std::max(1u, mipWidth / 2);
            mipHeight = std::max(1u, mipHeight / 2);
        }

        // Uniform buffer for bloom parameters: one 256-byte slot per pass, because all
        // passes are recorded into one submit (a single shared slot would be overwritten)
        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = kBloomUniformStride * 2 * kBloomMipLevels;
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        bloomUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);

        // Linear sampler for bloom
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        bloomSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Downsample shader (with threshold for first pass)
        const char* downsampleShader = R"(
struct BloomUniforms {
    texelSize: vec2f,
    threshold: f32,
    firstPass: i32,
}

@group(0) @binding(0) var<uniform> uniforms: BloomUniforms;
@group(0) @binding(1) var inputTex: texture_2d<f32>;
@group(0) @binding(2) var outputTex: texture_storage_2d<rgba16float, write>;
@group(0) @binding(3) var texSampler: sampler;

fn luminance(c: vec3f) -> f32 {
    return dot(c, vec3f(0.2126, 0.7152, 0.0722));
}

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    let outputSize = textureDimensions(outputTex);
    if (globalId.x >= outputSize.x || globalId.y >= outputSize.y) {
        return;
    }

    let uv = (vec2f(globalId.xy) + 0.5) / vec2f(outputSize);

    // 13-tap downsampling filter for better quality
    let a = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-1.0, -1.0), 0.0).rgb;
    let b = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 0.0, -1.0), 0.0).rgb;
    let c = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 1.0, -1.0), 0.0).rgb;
    let d = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-0.5, -0.5), 0.0).rgb;
    let e = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 0.5, -0.5), 0.0).rgb;
    let f = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-1.0,  0.0), 0.0).rgb;
    let g = textureSampleLevel(inputTex, texSampler, uv, 0.0).rgb;
    let h = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 1.0,  0.0), 0.0).rgb;
    let i = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-0.5,  0.5), 0.0).rgb;
    let j = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 0.5,  0.5), 0.0).rgb;
    let k = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-1.0,  1.0), 0.0).rgb;
    let l = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 0.0,  1.0), 0.0).rgb;
    let m = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 1.0,  1.0), 0.0).rgb;

    var color = (d + e + i + j) * 0.5;
    color += (a + b + g + f) * 0.125;
    color += (b + c + h + g) * 0.125;
    color += (f + g + l + k) * 0.125;
    color += (g + h + m + l) * 0.125;
    color *= 0.25;

    // Apply threshold on first pass
    if (uniforms.firstPass == 1) {
        let brightness = luminance(color);
        let contribution = max(0.0, brightness - uniforms.threshold) / max(brightness, 0.0001);
        color *= contribution;
    }

    textureStore(outputTex, vec2i(globalId.xy), vec4f(color, 1.0));
}
)";

        // Upsample shader (tent filter + additive blend)
        const char* upsampleShader = R"(
struct BloomUniforms {
    texelSize: vec2f,
    threshold: f32,
    firstPass: i32,
}

@group(0) @binding(0) var<uniform> uniforms: BloomUniforms;
@group(0) @binding(1) var inputTex: texture_2d<f32>;
@group(0) @binding(2) var outputTex: texture_storage_2d<rgba16float, write>;
@group(0) @binding(3) var texSampler: sampler;
@group(0) @binding(4) var accumTex: texture_2d<f32>;

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    let outputSize = textureDimensions(outputTex);
    if (globalId.x >= outputSize.x || globalId.y >= outputSize.y) {
        return;
    }

    let uv = (vec2f(globalId.xy) + 0.5) / vec2f(outputSize);

    // 9-tap tent filter for upsampling
    let a = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-1.0, -1.0), 0.0).rgb;
    let b = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 0.0, -1.0), 0.0).rgb;
    let c = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 1.0, -1.0), 0.0).rgb;
    let d = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-1.0,  0.0), 0.0).rgb;
    let e = textureSampleLevel(inputTex, texSampler, uv, 0.0).rgb;
    let f = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 1.0,  0.0), 0.0).rgb;
    let g = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f(-1.0,  1.0), 0.0).rgb;
    let h = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 0.0,  1.0), 0.0).rgb;
    let i = textureSampleLevel(inputTex, texSampler, uv + uniforms.texelSize * vec2f( 1.0,  1.0), 0.0).rgb;

    var color = e * 4.0;
    color += (b + d + f + h) * 2.0;
    color += (a + c + g + i);
    color *= 1.0 / 16.0;

    // Add to accumulator
    let accum = textureSampleLevel(accumTex, texSampler, uv, 0.0).rgb;
    color += accum;

    textureStore(outputTex, vec2i(globalId.xy), vec4f(color, 1.0));
}
)";

        // Create shader modules
        WGPUShaderSourceWGSL downWgsl = {};
        downWgsl.chain.sType = WGPUSType_ShaderSourceWGSL;
        downWgsl.code = toStringView(downsampleShader);
        WGPUShaderModuleDescriptor downShaderDesc = {};
        downShaderDesc.nextInChain = &downWgsl.chain;
        WGPUShaderModule downsampleModule = wgpuDeviceCreateShaderModule(device, &downShaderDesc);

        WGPUShaderSourceWGSL upWgsl = {};
        upWgsl.chain.sType = WGPUSType_ShaderSourceWGSL;
        upWgsl.code = toStringView(upsampleShader);
        WGPUShaderModuleDescriptor upShaderDesc = {};
        upShaderDesc.nextInChain = &upWgsl.chain;
        WGPUShaderModule upsampleModule = wgpuDeviceCreateShaderModule(device, &upShaderDesc);

        // Bind group layout for downsample (4 bindings)
        WGPUBindGroupLayoutEntry downLayoutEntries[4] = {};
        downLayoutEntries[0].binding = 0;
        downLayoutEntries[0].visibility = WGPUShaderStage_Compute;
        downLayoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        downLayoutEntries[1].binding = 1;
        downLayoutEntries[1].visibility = WGPUShaderStage_Compute;
        downLayoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        downLayoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        downLayoutEntries[2].binding = 2;
        downLayoutEntries[2].visibility = WGPUShaderStage_Compute;
        downLayoutEntries[2].storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        downLayoutEntries[2].storageTexture.format = WGPUTextureFormat_RGBA16Float;
        downLayoutEntries[2].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        downLayoutEntries[3].binding = 3;
        downLayoutEntries[3].visibility = WGPUShaderStage_Compute;
        downLayoutEntries[3].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor downLayoutDesc = {};
        downLayoutDesc.entryCount = 4;
        downLayoutDesc.entries = downLayoutEntries;
        bloomBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &downLayoutDesc);

        // Bind group layout for upsample (5 bindings - includes accumulator)
        WGPUBindGroupLayoutEntry upLayoutEntries[5] = {};
        for (int i = 0; i < 4; i++) upLayoutEntries[i] = downLayoutEntries[i];
        upLayoutEntries[4].binding = 4;
        upLayoutEntries[4].visibility = WGPUShaderStage_Compute;
        upLayoutEntries[4].texture.sampleType = WGPUTextureSampleType_Float;
        upLayoutEntries[4].texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutDescriptor upLayoutDesc = {};
        upLayoutDesc.entryCount = 5;
        upLayoutDesc.entries = upLayoutEntries;
        WGPUBindGroupLayout upsampleLayout = wgpuDeviceCreateBindGroupLayout(device, &upLayoutDesc);

        // Create pipelines
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &bloomBindGroupLayout_;
        WGPUPipelineLayout downPipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        pipelineLayoutDesc.bindGroupLayouts = &upsampleLayout;
        WGPUPipelineLayout upPipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = downPipelineLayout;
        pipelineDesc.compute.module = downsampleModule;
        pipelineDesc.compute.entryPoint = toStringView("main");
        bloomDownsamplePipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        pipelineDesc.layout = upPipelineLayout;
        pipelineDesc.compute.module = upsampleModule;
        bloomUpsamplePipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        // Create downsample bind groups.
        // The first pass reads the lighting output; bloomSourceBindGroups_ are variants
        // that read the current TAA history buffer (picked per frame - it ping-pongs).
        auto makeDownsampleGroup = [&](int level, WGPUTextureView input) {
            WGPUBindGroupEntry entries[4] = {};
            entries[0].binding = 0;
            entries[0].buffer = bloomUniformBuffer_;
            entries[0].offset = kBloomUniformStride * static_cast<uint64_t>(level);
            entries[0].size = 32;
            entries[1].binding = 1;
            entries[1].textureView = input;
            entries[2].binding = 2;
            entries[2].textureView = bloomViews_[level];
            entries[3].binding = 3;
            entries[3].sampler = bloomSampler_;
            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bloomBindGroupLayout_;
            bgDesc.entryCount = 4;
            bgDesc.entries = entries;
            return wgpuDeviceCreateBindGroup(device, &bgDesc);
        };
        for (int h = 0; h < 2; h++) {
            bloomSourceBindGroups_[h] = makeDownsampleGroup(0, taaHistoryView_[h]);
        }

        mipWidth = textureWidth_ / 2;
        mipHeight = textureHeight_ / 2;
        for (int i = 0; i < kBloomMipLevels; i++) {
            WGPUBindGroupEntry entries[4] = {};
            entries[0].binding = 0;
            entries[0].buffer = bloomUniformBuffer_;
            entries[0].offset = kBloomUniformStride * static_cast<uint64_t>(i);
            entries[0].size = 32;
            entries[1].binding = 1;
            entries[1].textureView = (i == 0) ? outputTextureView_ : bloomViews_[i-1];
            entries[2].binding = 2;
            entries[2].textureView = bloomViews_[i];
            entries[3].binding = 3;
            entries[3].sampler = bloomSampler_;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bloomBindGroupLayout_;
            bgDesc.entryCount = 4;
            bgDesc.entries = entries;
            bloomDownsampleBindGroups_[i] = wgpuDeviceCreateBindGroup(device, &bgDesc);

            mipWidth = std::max(1u, mipWidth / 2);
            mipHeight = std::max(1u, mipHeight / 2);
        }

        // Create upsample bind groups (upsamples from smaller to larger mip)
        for (int i = kBloomMipLevels - 2; i >= 0; i--) {
            WGPUBindGroupEntry entries[5] = {};
            entries[0].binding = 0;
            entries[0].buffer = bloomUniformBuffer_;
            entries[0].offset = kBloomUniformStride * static_cast<uint64_t>(kBloomMipLevels + i);
            entries[0].size = 32;
            entries[1].binding = 1;
            // Read from smaller mip (or previous upsample result stored in blur texture)
            entries[1].textureView = (i == kBloomMipLevels - 2) ? bloomViews_[i+1] : bloomBlurViews_[i+1];
            entries[2].binding = 2;
            entries[2].textureView = bloomBlurViews_[i];  // Write to blur texture as accumulator
            entries[3].binding = 3;
            entries[3].sampler = bloomSampler_;
            entries[4].binding = 4;
            entries[4].textureView = bloomViews_[i];  // Current mip as accumulator base

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = upsampleLayout;
            bgDesc.entryCount = 5;
            bgDesc.entries = entries;
            bloomUpsampleBindGroups_[i] = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        wgpuBindGroupLayoutRelease(upsampleLayout);
        wgpuPipelineLayoutRelease(downPipelineLayout);
        wgpuPipelineLayoutRelease(upPipelineLayout);
        wgpuShaderModuleRelease(downsampleModule);
        wgpuShaderModuleRelease(upsampleModule);

        // Recreate blit bind groups with actual bloom texture (bloomBlurViews_[0])
        // First, recreate the main blitBindGroup_
        if (blitBindGroup_) {
            wgpuBindGroupRelease(blitBindGroup_);
        }
        WGPUBindGroupEntry blitEntries[5] = {};
        blitEntries[0].binding = 0;
        blitEntries[0].textureView = outputTextureView_;
        blitEntries[1].binding = 1;
        blitEntries[1].sampler = blitSampler_;
        blitEntries[2].binding = 2;
        blitEntries[2].textureView = ssrTextureView_;
        blitEntries[3].binding = 3;
        blitEntries[3].textureView = bloomBlurViews_[0];  // Final bloom result
        blitEntries[4].binding = 4;
        blitEntries[4].buffer = blitUniformBuffer_;
        blitEntries[4].size = 32;

        WGPUBindGroupDescriptor blitBindDesc = {};
        blitBindDesc.layout = blitBindGroupLayout_;
        blitBindDesc.entryCount = 5;
        blitBindDesc.entries = blitEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &blitBindDesc);

        // Recreate TAA blit bind groups with actual bloom texture
        for (int i = 0; i < 2; i++) {
            if (taaBlitBindGroup_[i]) {
                wgpuBindGroupRelease(taaBlitBindGroup_[i]);
            }
            WGPUBindGroupEntry taaBlitEntries[5] = {};
            taaBlitEntries[0].binding = 0;
            taaBlitEntries[0].textureView = taaHistoryView_[i];
            taaBlitEntries[1].binding = 1;
            taaBlitEntries[1].sampler = blitSampler_;
            taaBlitEntries[2].binding = 2;
            taaBlitEntries[2].textureView = ssrTextureView_;  // SSR is already in TAA output, use dummy
            taaBlitEntries[3].binding = 3;
            taaBlitEntries[3].textureView = bloomBlurViews_[0];  // Final bloom result
            taaBlitEntries[4].binding = 4;
            taaBlitEntries[4].buffer = blitUniformBuffer_;
            taaBlitEntries[4].size = 32;

            WGPUBindGroupDescriptor taaBindDesc = {};
            taaBindDesc.layout = blitBindGroupLayout_;
            taaBindDesc.entryCount = 5;
            taaBindDesc.entries = taaBlitEntries;
            taaBlitBindGroup_[i] = wgpuDeviceCreateBindGroup(device, &taaBindDesc);
        }
    }

    void renderBloomPass() {
        if (!bloomEnabled_) return;

        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        // Downsample passes
        uint32_t mipWidth = textureWidth_ / 2;
        uint32_t mipHeight = textureHeight_ / 2;

        for (int i = 0; i < kBloomMipLevels; i++) {
            // Update uniforms for this mip
            struct BloomUniforms {
                float texelSize[2];
                float threshold;
                int firstPass;
            } uniforms;

            uint32_t srcWidth = (i == 0) ? textureWidth_ : mipWidth * 2;
            uint32_t srcHeight = (i == 0) ? textureHeight_ : mipHeight * 2;
            uniforms.texelSize[0] = 1.0f / static_cast<float>(srcWidth);
            uniforms.texelSize[1] = 1.0f / static_cast<float>(srcHeight);
            uniforms.threshold = bloomThreshold_;
            uniforms.firstPass = (i == 0) ? 1 : 0;

            wgpuQueueWriteBuffer(ctx_.queue(), bloomUniformBuffer_, kBloomUniformStride * static_cast<uint64_t>(i),
                                 &uniforms, sizeof(uniforms));

            // First pass reads the latest TAA output (index already swapped by renderTAAPass)
            WGPUBindGroup group = bloomDownsampleBindGroups_[i];
            if (i == 0 && taaEnabled_ && bloomSourceBindGroups_[taaHistoryIndex_]) {
                group = bloomSourceBindGroups_[taaHistoryIndex_];
            }

            WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(commandEncoder, nullptr);
            wgpuComputePassEncoderSetPipeline(computePass, bloomDownsamplePipeline_);
            wgpuComputePassEncoderSetBindGroup(computePass, 0, group, 0, nullptr);

            uint32_t workgroupsX = (std::max(1u, mipWidth) + 7) / 8;
            uint32_t workgroupsY = (std::max(1u, mipHeight) + 7) / 8;
            wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);
            wgpuComputePassEncoderEnd(computePass);
            wgpuComputePassEncoderRelease(computePass);

            mipWidth = std::max(1u, mipWidth / 2);
            mipHeight = std::max(1u, mipHeight / 2);
        }

        // Upsample passes (from smallest to largest)
        for (int i = kBloomMipLevels - 2; i >= 0; i--) {
            // Calculate output size for this level
            uint32_t outWidth = textureWidth_ / (2 << i);
            uint32_t outHeight = textureHeight_ / (2 << i);

            // Calculate input texel size (from smaller mip)
            uint32_t inWidth = outWidth / 2;
            uint32_t inHeight = outHeight / 2;

            struct BloomUniforms {
                float texelSize[2];
                float threshold;
                int firstPass;
            } uniforms;
            uniforms.texelSize[0] = 1.0f / static_cast<float>(std::max(1u, inWidth));
            uniforms.texelSize[1] = 1.0f / static_cast<float>(std::max(1u, inHeight));
            uniforms.threshold = 0.0f;
            uniforms.firstPass = 0;

            wgpuQueueWriteBuffer(ctx_.queue(), bloomUniformBuffer_,
                                 kBloomUniformStride * static_cast<uint64_t>(kBloomMipLevels + i),
                                 &uniforms, sizeof(uniforms));

            WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(commandEncoder, nullptr);
            wgpuComputePassEncoderSetPipeline(computePass, bloomUpsamplePipeline_);
            wgpuComputePassEncoderSetBindGroup(computePass, 0, bloomUpsampleBindGroups_[i], 0, nullptr);

            uint32_t workgroupsX = (std::max(1u, outWidth) + 7) / 8;
            uint32_t workgroupsY = (std::max(1u, outHeight) + 7) / 8;
            wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);
            wgpuComputePassEncoderEnd(computePass);
            wgpuComputePassEncoderRelease(computePass);
        }

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void createSSAOPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct SSAOUniforms {
    invProj: mat4x4f,
    proj: mat4x4f,
    view: mat4x4f,   // G-buffer normals are world-space; SSAO works in view space
    radius: f32,
    bias: f32,
    intensity: f32,
    noiseScale: vec2f,
    padding: vec3f,
}

struct SSAOKernel {
    samples: array<vec4f, 32>,
}

@group(0) @binding(0) var<uniform> uniforms: SSAOUniforms;
@group(0) @binding(1) var<uniform> kernel: SSAOKernel;
@group(0) @binding(2) var gBufferNormal: texture_2d<f32>;
@group(0) @binding(3) var gBufferDepth: texture_depth_2d;
@group(0) @binding(4) var noiseTex: texture_2d<f32>;
@group(0) @binding(5) var texSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

fn decodeNormal(encoded: vec2f) -> vec3f {
    var n = vec3f(encoded.xy, 1.0 - abs(encoded.x) - abs(encoded.y));
    if (n.z < 0.0) {
        n = vec3f(
            (1.0 - abs(n.y)) * select(-1.0, 1.0, n.x >= 0.0),
            (1.0 - abs(n.x)) * select(-1.0, 1.0, n.y >= 0.0),
            n.z
        );
    }
    return normalize(n);
}

fn getViewPos(uv: vec2f, depth: f32) -> vec3f {
    let ndc = vec4f(uv * 2.0 - 1.0, depth, 1.0);
    let clipPos = vec4f(ndc.x, -ndc.y, ndc.z, 1.0);
    let viewPos = uniforms.invProj * clipPos;
    return viewPos.xyz / viewPos.w;
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) f32 {
    let texCoord = vec2i(in.uv * vec2f(textureDimensions(gBufferNormal)));
    let depth = textureLoad(gBufferDepth, texCoord, 0);

    // Sample noise first (must be in uniform control flow)
    let noiseUV = in.uv * uniforms.noiseScale;
    let noise = textureSample(noiseTex, texSampler, noiseUV).xy * 2.0 - 1.0;

    if (depth >= 1.0) {
        return 1.0;
    }

    let normalData = textureLoad(gBufferNormal, texCoord, 0);
    let normal = normalize((uniforms.view * vec4f(decodeNormal(normalData.xy), 0.0)).xyz);
    let fragPos = getViewPos(in.uv, depth);

    // Create TBN matrix from noise
    let tangent = normalize(vec3f(noise.x, noise.y, 0.0) - normal * dot(vec3f(noise.x, noise.y, 0.0), normal));
    let bitangent = cross(normal, tangent);
    let TBN = mat3x3f(tangent, bitangent, normal);

    var occlusion = 0.0;
    for (var i = 0; i < 32; i++) {
        // Get sample position in view space
        var sampleDir = TBN * kernel.samples[i].xyz;
        var samplePos = fragPos + sampleDir * uniforms.radius;

        // Project sample to screen space
        var offset = uniforms.proj * vec4f(samplePos, 1.0);
        offset = offset / offset.w;
        let sampleUV = offset.xy * vec2f(0.5, -0.5) + 0.5;

        // Get depth at sample position
        let sampleTexCoord = vec2i(sampleUV * vec2f(textureDimensions(gBufferDepth)));
        let sampleDepth = textureLoad(gBufferDepth, sampleTexCoord, 0);
        let sampleViewPos = getViewPos(sampleUV, sampleDepth);

        // Range check and accumulate
        let rangeCheck = smoothstep(0.0, 1.0, uniforms.radius / abs(fragPos.z - sampleViewPos.z));
        occlusion += select(0.0, 1.0, sampleViewPos.z >= samplePos.z + uniforms.bias) * rangeCheck;
    }

    occlusion = 1.0 - (occlusion / 32.0);
    return pow(occlusion, uniforms.intensity);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[6] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[3].binding = 3;
        layoutEntries[3].visibility = WGPUShaderStage_Fragment;
        layoutEntries[3].texture.sampleType = WGPUTextureSampleType_Depth;
        layoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[4].binding = 4;
        layoutEntries[4].visibility = WGPUShaderStage_Fragment;
        layoutEntries[4].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[4].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[5].binding = 5;
        layoutEntries[5].visibility = WGPUShaderStage_Fragment;
        layoutEntries[5].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 6;
        layoutDesc.entries = layoutEntries;
        ssaoBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &ssaoBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Color target
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_R8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        ssaoPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Persistent SSAO uniform buffer (bound here, written every frame in renderSSAOPass)
        if (!ssaoUniformBuffer_) {
            WGPUBufferDescriptor ssaoUniformDesc = {};
            ssaoUniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
            ssaoUniformDesc.size = 256;  // Padded for alignment
            ssaoUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ssaoUniformDesc);
        }

        // Depth-only view
        WGPUTextureViewDescriptor depthOnlyViewDesc = {};
        depthOnlyViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthOnlyViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthOnlyViewDesc.mipLevelCount = 1;
        depthOnlyViewDesc.arrayLayerCount = 1;
        depthOnlyViewDesc.aspect = WGPUTextureAspect_DepthOnly;
        WGPUTextureView depthOnlyView = wgpuTextureCreateView(gBufferDepthStencil_, &depthOnlyViewDesc);

        // Create sampler for noise texture
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Nearest;
        samplerDesc.minFilter = WGPUFilterMode_Nearest;
        samplerDesc.maxAnisotropy = 1;
        WGPUSampler noiseSampler = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Bind group
        WGPUBindGroupEntry bindEntries[6] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = ssaoUniformBuffer_;
        bindEntries[0].size = 256;

        bindEntries[1].binding = 1;
        bindEntries[1].buffer = ssaoKernelBuffer_;
        bindEntries[1].size = sizeof(glm::vec4) * kSSAOKernelSize;

        bindEntries[2].binding = 2;
        bindEntries[2].textureView = gBufferNormalMetallicView_;

        bindEntries[3].binding = 3;
        bindEntries[3].textureView = depthOnlyView;

        bindEntries[4].binding = 4;
        bindEntries[4].textureView = ssaoNoiseView_;

        bindEntries[5].binding = 5;
        bindEntries[5].sampler = noiseSampler;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = ssaoBindGroupLayout_;
        bindGroupDesc.entryCount = 6;
        bindGroupDesc.entries = bindEntries;
        ssaoBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuShaderModuleRelease(shaderModule);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createSSAOBlurPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
@group(0) @binding(0) var ssaoTex: texture_2d<f32>;
@group(0) @binding(1) var texSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) f32 {
    let texelSize = 1.0 / vec2f(textureDimensions(ssaoTex));

    var result = 0.0;
    for (var x = -2; x <= 2; x++) {
        for (var y = -2; y <= 2; y++) {
            let offset = vec2f(f32(x), f32(y)) * texelSize;
            result += textureSample(ssaoTex, texSampler, in.uv + offset).r;
        }
    }
    return result / 25.0;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[2] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 2;
        layoutDesc.entries = layoutEntries;
        ssaoBlurBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &ssaoBlurBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Color target
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_R8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        ssaoBlurPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Sampler
        WGPUSamplerDescriptor blurSamplerDesc = {};
        blurSamplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        blurSamplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        blurSamplerDesc.magFilter = WGPUFilterMode_Linear;
        blurSamplerDesc.minFilter = WGPUFilterMode_Linear;
        blurSamplerDesc.maxAnisotropy = 1;
        WGPUSampler blurSampler = wgpuDeviceCreateSampler(device, &blurSamplerDesc);

        // Bind group
        WGPUBindGroupEntry bindEntries[2] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].textureView = ssaoTextureView_;

        bindEntries[1].binding = 1;
        bindEntries[1].sampler = blurSampler;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = ssaoBlurBindGroupLayout_;
        bindGroupDesc.entryCount = 2;
        bindGroupDesc.entries = bindEntries;
        ssaoBlurBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuShaderModuleRelease(shaderModule);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void renderSSAOPass() {
        WGPUDevice device = ctx_.device();

        // Update SSAO uniforms
        struct SSAOUniforms {
            float invProj[16];
            float proj[16];
            float view[16];
            float radius;
            float bias;
            float intensity;
            float padding1;
            float noiseScale[2];
            float padding2[2];
        } ssaoUniforms;

        // Same (jittered) projection the G-buffer depth was rendered with
        const glm::mat4& proj = frameProj_;
        glm::mat4 invProj = glm::inverse(proj);

        std::memcpy(ssaoUniforms.invProj, glm::value_ptr(invProj), 64);
        std::memcpy(ssaoUniforms.proj, glm::value_ptr(proj), 64);
        std::memcpy(ssaoUniforms.view, glm::value_ptr(frameView_), 64);
        ssaoUniforms.radius = ssaoRadius_;
        ssaoUniforms.bias = ssaoBias_;
        ssaoUniforms.intensity = ssaoIntensity_;
        ssaoUniforms.noiseScale[0] = static_cast<float>(textureWidth_) / static_cast<float>(kSSAONoiseSize);
        ssaoUniforms.noiseScale[1] = static_cast<float>(textureHeight_) / static_cast<float>(kSSAONoiseSize);

        wgpuQueueWriteBuffer(ctx_.queue(), ssaoUniformBuffer_, 0, &ssaoUniforms, sizeof(ssaoUniforms));

        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = ssaoTextureView_;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {1.0f, 1.0f, 1.0f, 1.0f};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, ssaoPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, ssaoBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void renderSSAOBlurPass() {
        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = ssaoBlurTextureView_;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {1.0f, 1.0f, 1.0f, 1.0f};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, ssaoBlurPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, ssaoBlurBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void createGeometry() {
        WGPUDevice device = ctx_.device();
        std::vector<float> vertices;

        // Cube vertices
        float cubeVerts[] = {
            // Front face - pos, normal, uv, tangent
            -0.5f, -0.5f,  0.5f,   0, 0, 1,   0, 0,   1, 0, 0,
             0.5f, -0.5f,  0.5f,   0, 0, 1,   1, 0,   1, 0, 0,
             0.5f,  0.5f,  0.5f,   0, 0, 1,   1, 1,   1, 0, 0,
            -0.5f, -0.5f,  0.5f,   0, 0, 1,   0, 0,   1, 0, 0,
             0.5f,  0.5f,  0.5f,   0, 0, 1,   1, 1,   1, 0, 0,
            -0.5f,  0.5f,  0.5f,   0, 0, 1,   0, 1,   1, 0, 0,
            // Back face
             0.5f, -0.5f, -0.5f,   0, 0, -1,  0, 0,   -1, 0, 0,
            -0.5f, -0.5f, -0.5f,   0, 0, -1,  1, 0,   -1, 0, 0,
            -0.5f,  0.5f, -0.5f,   0, 0, -1,  1, 1,   -1, 0, 0,
             0.5f, -0.5f, -0.5f,   0, 0, -1,  0, 0,   -1, 0, 0,
            -0.5f,  0.5f, -0.5f,   0, 0, -1,  1, 1,   -1, 0, 0,
             0.5f,  0.5f, -0.5f,   0, 0, -1,  0, 1,   -1, 0, 0,
            // Top face
            -0.5f,  0.5f,  0.5f,   0, 1, 0,   0, 0,   1, 0, 0,
             0.5f,  0.5f,  0.5f,   0, 1, 0,   1, 0,   1, 0, 0,
             0.5f,  0.5f, -0.5f,   0, 1, 0,   1, 1,   1, 0, 0,
            -0.5f,  0.5f,  0.5f,   0, 1, 0,   0, 0,   1, 0, 0,
             0.5f,  0.5f, -0.5f,   0, 1, 0,   1, 1,   1, 0, 0,
            -0.5f,  0.5f, -0.5f,   0, 1, 0,   0, 1,   1, 0, 0,
            // Bottom face
            -0.5f, -0.5f, -0.5f,   0, -1, 0,  0, 0,   1, 0, 0,
             0.5f, -0.5f, -0.5f,   0, -1, 0,  1, 0,   1, 0, 0,
             0.5f, -0.5f,  0.5f,   0, -1, 0,  1, 1,   1, 0, 0,
            -0.5f, -0.5f, -0.5f,   0, -1, 0,  0, 0,   1, 0, 0,
             0.5f, -0.5f,  0.5f,   0, -1, 0,  1, 1,   1, 0, 0,
            -0.5f, -0.5f,  0.5f,   0, -1, 0,  0, 1,   1, 0, 0,
            // Right face
             0.5f, -0.5f,  0.5f,   1, 0, 0,   0, 0,   0, 0, 1,
             0.5f, -0.5f, -0.5f,   1, 0, 0,   1, 0,   0, 0, 1,
             0.5f,  0.5f, -0.5f,   1, 0, 0,   1, 1,   0, 0, 1,
             0.5f, -0.5f,  0.5f,   1, 0, 0,   0, 0,   0, 0, 1,
             0.5f,  0.5f, -0.5f,   1, 0, 0,   1, 1,   0, 0, 1,
             0.5f,  0.5f,  0.5f,   1, 0, 0,   0, 1,   0, 0, 1,
            // Left face
            -0.5f, -0.5f, -0.5f,  -1, 0, 0,   0, 0,   0, 0, -1,
            -0.5f, -0.5f,  0.5f,  -1, 0, 0,   1, 0,   0, 0, -1,
            -0.5f,  0.5f,  0.5f,  -1, 0, 0,   1, 1,   0, 0, -1,
            -0.5f, -0.5f, -0.5f,  -1, 0, 0,   0, 0,   0, 0, -1,
            -0.5f,  0.5f,  0.5f,  -1, 0, 0,   1, 1,   0, 0, -1,
            -0.5f,  0.5f, -0.5f,  -1, 0, 0,   0, 1,   0, 0, -1,
        };

        for (size_t i = 0; i < sizeof(cubeVerts) / sizeof(float); ++i) {
            vertices.push_back(cubeVerts[i]);
        }

        // Ground plane
        float planeVerts[] = {
            -5.0f, -0.5f, -5.0f,   0, 1, 0,   0, 0,    1, 0, 0,
             5.0f, -0.5f,  5.0f,   0, 1, 0,   5, 5,    1, 0, 0,
             5.0f, -0.5f, -5.0f,   0, 1, 0,   5, 0,    1, 0, 0,
            -5.0f, -0.5f, -5.0f,   0, 1, 0,   0, 0,    1, 0, 0,
            -5.0f, -0.5f,  5.0f,   0, 1, 0,   0, 5,    1, 0, 0,
             5.0f, -0.5f,  5.0f,   0, 1, 0,   5, 5,    1, 0, 0,
        };

        for (size_t i = 0; i < sizeof(planeVerts) / sizeof(float); ++i) {
            vertices.push_back(planeVerts[i]);
        }

        totalVertices_ = kNumCubeVertices + kNumPlaneVertices;

        WGPUBufferDescriptor bufferDesc = {};
        bufferDesc.size = vertices.size() * sizeof(float);
        bufferDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &bufferDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices.data(), bufferDesc.size);

        // Uniform buffer (larger for shadow matrices)
        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = kFrameUniformSize;  // see Uniforms struct in onRender
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);

        // Light buffer
        WGPUBufferDescriptor lightDesc = {};
        // 16 point lights * 8 floats + 12 control floats (numLights, ambient, visualization,
        // shadowsEnabled, shadowBias, sunIntensity, ssaoEnabled, ssaoIntensity,
        // iblEnabled, iblDiffuseIntensity, iblSpecularIntensity, padding)
        lightDesc.size = sizeof(float) * (kMaxPointLights * 8 + 16);
        lightDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        lightBuffer_ = wgpuDeviceCreateBuffer(device, &lightDesc);

        // Shadow uniform buffer (for shadow pass)
        WGPUBufferDescriptor shadowUniformDesc = {};
        shadowUniformDesc.size = 64;  // Single MVP matrix
        shadowUniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        shadowUniformBuffer_ = wgpuDeviceCreateBuffer(device, &shadowUniformDesc);

        // Tiled lighting buffers
        // All lights storage buffer: 1024 lights * 8 floats (position + color)
        WGPUBufferDescriptor allLightsDesc = {};
        allLightsDesc.size = sizeof(float) * kMaxTotalLights * 8;
        allLightsDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        allLightsBuffer_ = wgpuDeviceCreateBuffer(device, &allLightsDesc);

        // Light culling uniform buffer (screen size, tile counts, matrices)
        WGPUBufferDescriptor cullingUniformDesc = {};
        cullingUniformDesc.size = 256;  // invProj, screenSize, tileCount, etc.
        cullingUniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        lightCullingUniformBuffer_ = wgpuDeviceCreateBuffer(device, &cullingUniformDesc);

        // Tiled lighting uniform buffer for fragment shader (separate from compute)
        WGPUBufferDescriptor tiledLightingUniformDesc = {};
        tiledLightingUniformDesc.size = 16;  // TiledLightingUniforms: 4 u32s
        tiledLightingUniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        tiledLightingUniformBuffer_ = wgpuDeviceCreateBuffer(device, &tiledLightingUniformDesc);
    }

    // Calculate tangent vector from triangle vertices and UVs
    glm::vec3 calculateTangent(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
                                const glm::vec2& uv0, const glm::vec2& uv1, const glm::vec2& uv2) {
        glm::vec3 edge1 = p1 - p0;
        glm::vec3 edge2 = p2 - p0;
        glm::vec2 deltaUV1 = uv1 - uv0;
        glm::vec2 deltaUV2 = uv2 - uv0;

        float f = 1.0f / (deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y + 0.0001f);
        glm::vec3 tangent;
        tangent.x = f * (deltaUV2.y * edge1.x - deltaUV1.y * edge2.x);
        tangent.y = f * (deltaUV2.y * edge1.y - deltaUV1.y * edge2.y);
        tangent.z = f * (deltaUV2.y * edge1.z - deltaUV1.y * edge2.z);
        return glm::normalize(tangent);
    }

    void releaseModelTextures() {
        // Release per-primitive material bind groups
        for (auto& prim : primitives_) {
            if (prim.materialBindGroup) {
                wgpuBindGroupRelease(prim.materialBindGroup);
                prim.materialBindGroup = nullptr;
            }
        }
        primitives_.clear();

        // Release texture cache
        for (auto& [path, tex] : textureCache_) {
            if (tex.view) wgpuTextureViewRelease(tex.view);
            if (tex.texture) wgpuTextureRelease(tex.texture);
        }
        textureCache_.clear();

        // Release default textures
        if (defaultAlbedo_.view) { wgpuTextureViewRelease(defaultAlbedo_.view); defaultAlbedo_.view = nullptr; }
        if (defaultAlbedo_.texture) { wgpuTextureRelease(defaultAlbedo_.texture); defaultAlbedo_.texture = nullptr; }
        if (defaultNormal_.view) { wgpuTextureViewRelease(defaultNormal_.view); defaultNormal_.view = nullptr; }
        if (defaultNormal_.texture) { wgpuTextureRelease(defaultNormal_.texture); defaultNormal_.texture = nullptr; }
        if (defaultMetallicRoughness_.view) { wgpuTextureViewRelease(defaultMetallicRoughness_.view); defaultMetallicRoughness_.view = nullptr; }
        if (defaultMetallicRoughness_.texture) { wgpuTextureRelease(defaultMetallicRoughness_.texture); defaultMetallicRoughness_.texture = nullptr; }

        if (modelSampler_) { wgpuSamplerRelease(modelSampler_); modelSampler_ = nullptr; }
        hasModelTextures_ = false;
    }

    bool loadTextureFromFile(const std::string& path, WGPUTexture* outTexture, WGPUTextureView* outView) {
        // Use ResourceManager which supports WebP, PNG, JPEG, etc.
        sk_sp<SkImage> image = resources_.loadImage(path);
        if (!image) {
            return false;
        }

        int width = image->width();
        int height = image->height();

        // Read pixel data from SkImage
        SkImageInfo info = SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
        std::vector<uint8_t> pixels(width * height * 4);
        if (!image->readPixels(info, pixels.data(), width * 4, 0, 0)) {
            return false;
        }

        // Full mip chain: without mips, distant floors/walls alias and shimmer
        uint32_t mipCount = 1;
        for (int d = std::max(width, height); d > 1; d >>= 1) mipCount++;

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        texDesc.mipLevelCount = mipCount;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        *outTexture = wgpuDeviceCreateTexture(ctx_.device(), &texDesc);

        int w = width, h = height;
        std::vector<uint8_t> level = std::move(pixels);
        for (uint32_t mip = 0; mip < mipCount; mip++) {
            WGPUTexelCopyTextureInfo destTexture = {};
            destTexture.texture = *outTexture;
            destTexture.mipLevel = mip;

            WGPUTexelCopyBufferLayout dataLayout = {};
            dataLayout.bytesPerRow = static_cast<uint32_t>(w * 4);
            dataLayout.rowsPerImage = static_cast<uint32_t>(h);

            WGPUExtent3D writeSize = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
            wgpuQueueWriteTexture(ctx_.queue(), &destTexture, level.data(), level.size(), &dataLayout, &writeSize);

            if (mip + 1 < mipCount) {
                level = downsample2x(level, w, h);
                w = std::max(1, w / 2);
                h = std::max(1, h / 2);
            }
        }

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = mipCount;
        viewDesc.arrayLayerCount = 1;
        *outView = wgpuTextureCreateView(*outTexture, &viewDesc);

        return true;
    }

    // 2x2 box filter for RGBA8 mip generation (handles odd sizes by clamping)
    static std::vector<uint8_t> downsample2x(const std::vector<uint8_t>& src, int w, int h) {
        const int dw = std::max(1, w / 2);
        const int dh = std::max(1, h / 2);
        std::vector<uint8_t> dst(static_cast<size_t>(dw) * static_cast<size_t>(dh) * 4);
        for (int y = 0; y < dh; y++) {
            const int y0 = std::min(y * 2, h - 1), y1 = std::min(y * 2 + 1, h - 1);
            for (int x = 0; x < dw; x++) {
                const int x0 = std::min(x * 2, w - 1), x1 = std::min(x * 2 + 1, w - 1);
                for (int c = 0; c < 4; c++) {
                    const int sum = src[(static_cast<size_t>(y0) * w + x0) * 4 + c] +
                                    src[(static_cast<size_t>(y0) * w + x1) * 4 + c] +
                                    src[(static_cast<size_t>(y1) * w + x0) * 4 + c] +
                                    src[(static_cast<size_t>(y1) * w + x1) * 4 + c];
                    dst[(static_cast<size_t>(y) * dw + x) * 4 + c] = static_cast<uint8_t>((sum + 2) / 4);
                }
            }
        }
        return dst;
    }

    void createSinglePixelTexture(uint8_t r, uint8_t g, uint8_t b, uint8_t a, WGPUTexture* outTexture, WGPUTextureView* outView) {
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {1, 1, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        *outTexture = wgpuDeviceCreateTexture(ctx_.device(), &texDesc);

        uint8_t pixel[4] = {r, g, b, a};
        WGPUTexelCopyTextureInfo destTexture = {};
        destTexture.texture = *outTexture;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = 4;
        dataLayout.rowsPerImage = 1;

        WGPUExtent3D writeSize = {1, 1, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destTexture, pixel, 4, &dataLayout, &writeSize);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        *outView = wgpuTextureCreateView(*outTexture, &viewDesc);
    }

    // Try to load a texture, attempting alternative extensions if needed
    bool loadTextureWithFallback(const std::string& basePath, WGPUTexture* outTexture, WGPUTextureView* outView) {
        // Try the original path first
        if (loadTextureFromFile(basePath, outTexture, outView)) {
            return true;
        }

        // Try alternative extensions
        std::filesystem::path p(basePath);
        std::string stem = p.stem().string();
        std::string dir = p.parent_path().string();
        if (!dir.empty()) dir += "/";

        const char* extensions[] = {".jpg", ".jpeg", ".png", ".tga", ".bmp"};
        for (const char* ext : extensions) {
            std::string altPath = dir + stem + ext;
            if (loadTextureFromFile(altPath, outTexture, outView)) {
                printf("  (loaded fallback: %s)\n", altPath.c_str());
                return true;
            }
        }
        return false;
    }

    // Ensure the shared sampler exists
    void ensureSamplerExists() {
        if (!modelSampler_) {
            WGPUSamplerDescriptor samplerDesc = {};
            samplerDesc.addressModeU = WGPUAddressMode_Repeat;
            samplerDesc.addressModeV = WGPUAddressMode_Repeat;
            samplerDesc.magFilter = WGPUFilterMode_Linear;
            samplerDesc.minFilter = WGPUFilterMode_Linear;
            samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
            samplerDesc.lodMaxClamp = 32.0f;
            samplerDesc.maxAnisotropy = 8;  // sharp floors at grazing angles
            modelSampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);
        }
    }

    // Create material bind group for a glTF material (uses ResourceManager with base path already set)
    WGPUBindGroup createMaterialBindGroupForMaterial(const cgltf_material* mat) {
        ensureSamplerExists();

        WGPUTextureView albedoView = nullptr;
        WGPUTextureView normalView = nullptr;
        WGPUTextureView mrView = nullptr;

        if (mat && mat->has_pbr_metallic_roughness) {
            // Base color texture
            if (mat->pbr_metallic_roughness.base_color_texture.texture) {
                cgltf_texture* tex = mat->pbr_metallic_roughness.base_color_texture.texture;
                if (tex->image && tex->image->uri) {
                    CachedTexture* cached = getOrLoadTexture(tex->image->uri);
                    if (cached) albedoView = cached->view;
                }
            }
            // Metallic-roughness texture
            if (mat->pbr_metallic_roughness.metallic_roughness_texture.texture) {
                cgltf_texture* tex = mat->pbr_metallic_roughness.metallic_roughness_texture.texture;
                if (tex->image && tex->image->uri) {
                    CachedTexture* cached = getOrLoadTexture(tex->image->uri);
                    if (cached) mrView = cached->view;
                }
            }
        }
        // Normal map
        if (mat && mat->normal_texture.texture) {
            cgltf_texture* tex = mat->normal_texture.texture;
            if (tex->image && tex->image->uri) {
                CachedTexture* cached = getOrLoadTexture(tex->image->uri);
                if (cached) normalView = cached->view;
            }
        }

        // glTF factors multiply the textures; with no MR texture the factors apply directly
        MaterialParams params;
        if (mat) {
            if (mat->has_pbr_metallic_roughness) {
                const auto& pbr = mat->pbr_metallic_roughness;
                for (int i = 0; i < 4; i++) params.baseColorFactor[i] = pbr.base_color_factor[i];
                params.metallicFactor = pbr.metallic_factor;
                params.roughnessFactor = pbr.roughness_factor;
            }
            params.alphaCutoff = (mat->alpha_mode == cgltf_alpha_mode_opaque) ? -1.0f
                               : (mat->alpha_mode == cgltf_alpha_mode_mask) ? mat->alpha_cutoff : 0.5f;
        }
        params.hasMetallicRoughnessTexture = mrView ? 1.0f : 0.0f;
        return createMaterialBindGroup(albedoView, normalView, mrView, params);
    }

    // Create a material bind group (Group 1) for the given textures
    WGPUBindGroup createMaterialBindGroup(WGPUTextureView albedo, WGPUTextureView normal, WGPUTextureView metallicRoughness,
                                          const MaterialParams& params) {
        WGPUDevice device = ctx_.device();

        // Ensure we have fallback resources
        ensureSamplerExists();
        ensureDefaultTexturesExist();

        WGPUBindGroupEntry bindEntries[5] = {};
        // Binding 0: Sampler
        bindEntries[0].binding = 0;
        bindEntries[0].sampler = modelSampler_;
        // Binding 1: Albedo texture
        bindEntries[1].binding = 1;
        bindEntries[1].textureView = albedo ? albedo : defaultAlbedo_.view;
        // Binding 2: Normal texture
        bindEntries[2].binding = 2;
        bindEntries[2].textureView = normal ? normal : defaultNormal_.view;
        // Binding 3: Metallic-roughness texture
        bindEntries[3].binding = 3;
        bindEntries[3].textureView = metallicRoughness ? metallicRoughness : defaultMetallicRoughness_.view;

        // Binding 4: material factors (the bind group keeps the buffer alive)
        WGPUBufferDescriptor paramsDesc = {};
        paramsDesc.size = sizeof(MaterialParams);
        paramsDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        WGPUBuffer paramsBuffer = wgpuDeviceCreateBuffer(device, &paramsDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), paramsBuffer, 0, &params, sizeof(params));
        bindEntries[4].binding = 4;
        bindEntries[4].buffer = paramsBuffer;
        bindEntries[4].size = sizeof(MaterialParams);

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = materialBindGroupLayout_;
        bindGroupDesc.entryCount = 5;
        bindGroupDesc.entries = bindEntries;
        WGPUBindGroup group = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);
        wgpuBufferRelease(paramsBuffer);
        return group;
    }

    // Ensure default textures exist
    void ensureDefaultTexturesExist() {
        if (!defaultAlbedo_.texture) {
            createSinglePixelTexture(180, 180, 180, 255, &defaultAlbedo_.texture, &defaultAlbedo_.view);
        }
        if (!defaultNormal_.texture) {
            createSinglePixelTexture(128, 128, 255, 255, &defaultNormal_.texture, &defaultNormal_.view);
        }
        if (!defaultMetallicRoughness_.texture) {
            createSinglePixelTexture(0, 128, 0, 255, &defaultMetallicRoughness_.texture, &defaultMetallicRoughness_.view);
        }
    }

    // Create a default primitive for built-in geometry (cube + plane)
    void createDefaultPrimitive() {
        ensureDefaultTexturesExist();
        ensureSamplerExists();

        // For built-in geometry, create a single primitive covering all vertices
        Primitive defaultPrim = {};
        defaultPrim.firstIndex = 0;
        defaultPrim.indexCount = 0;  // Will use vertex count instead
        defaultPrim.baseVertex = 0;
        defaultPrim.materialBindGroup = createMaterialBindGroup(
            defaultAlbedo_.view, defaultNormal_.view, defaultMetallicRoughness_.view, MaterialParams{});
        primitives_.push_back(defaultPrim);
    }

    // Load or get a cached texture
    CachedTexture* getOrLoadTexture(const std::string& uri) {
        // ResourceManager's base path only applies to filesystem lookups, so relative
        // glTF image URIs must be prefixed explicitly to resolve embedded (res://) files
        const std::string path = embeddedTextureDir_ + uri;
        auto it = textureCache_.find(path);
        if (it != textureCache_.end()) {
            return &it->second;
        }

        printf("  Loading texture: %s\n", path.c_str());
        CachedTexture tex;
        if (loadTextureWithFallback(path, &tex.texture, &tex.view)) {
            printf("  -> Loaded successfully\n");
            textureCache_[path] = tex;
            return &textureCache_[path];
        }
        printf("  -> FAILED to load\n");
        return nullptr;
    }

    // Append one triangle primitive with the node's world transform baked in.
    // Vertex layout: pos(3) normal(3) uv(2) tangent(3) = 11 floats.
    static void appendGltfPrimitive(const cgltf_primitive& prim, const glm::mat4& world,
                                    std::vector<float>& vertices, std::vector<uint32_t>& indices,
                                    glm::vec3& boundsMin, glm::vec3& boundsMax) {
        const cgltf_accessor* posAccessor = nullptr;
        const cgltf_accessor* normAccessor = nullptr;
        const cgltf_accessor* uvAccessor = nullptr;
        const cgltf_accessor* tangentAccessor = nullptr;

        for (size_t ai = 0; ai < prim.attributes_count; ai++) {
            const cgltf_attribute& attr = prim.attributes[ai];
            if (attr.type == cgltf_attribute_type_position) {
                posAccessor = attr.data;
            } else if (attr.type == cgltf_attribute_type_normal) {
                normAccessor = attr.data;
            } else if (attr.type == cgltf_attribute_type_texcoord && uvAccessor == nullptr) {
                uvAccessor = attr.data;
            } else if (attr.type == cgltf_attribute_type_tangent) {
                tangentAccessor = attr.data;
            }
        }
        if (!posAccessor) return;

        const glm::mat3 linear = glm::mat3(world);
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(linear));
        const size_t baseVertex = vertices.size() / 11;

        for (size_t vi = 0; vi < posAccessor->count; vi++) {
            float pos[3] = {0, 0, 0};
            float norm[3] = {0, 1, 0};
            float uv[2] = {0, 0};
            float tangent[4] = {1, 0, 0, 1};

            cgltf_accessor_read_float(posAccessor, vi, pos, 3);
            if (normAccessor) cgltf_accessor_read_float(normAccessor, vi, norm, 3);
            if (uvAccessor) cgltf_accessor_read_float(uvAccessor, vi, uv, 2);
            if (tangentAccessor) cgltf_accessor_read_float(tangentAccessor, vi, tangent, 4);

            const glm::vec3 wp = glm::vec3(world * glm::vec4(pos[0], pos[1], pos[2], 1.0f));
            const glm::vec3 wn = glm::normalize(normalMatrix * glm::vec3(norm[0], norm[1], norm[2]));
            // Keep the (1,0,0) "no tangent" sentinel intact so tangents get generated later
            glm::vec3 wt(tangent[0], tangent[1], tangent[2]);
            if (tangentAccessor) wt = glm::normalize(linear * wt);

            boundsMin = glm::min(boundsMin, wp);
            boundsMax = glm::max(boundsMax, wp);

            const float v[11] = {wp.x, wp.y, wp.z, wn.x, wn.y, wn.z, uv[0], uv[1], wt.x, wt.y, wt.z};
            vertices.insert(vertices.end(), v, v + 11);
        }

        // A mirroring transform (negative determinant) flips triangle winding
        const bool flip = glm::determinant(linear) < 0.0f;
        const size_t indexCount = prim.indices ? prim.indices->count : posAccessor->count;
        for (size_t ii = 0; ii + 2 < indexCount; ii += 3) {
            uint32_t tri[3];
            for (size_t k = 0; k < 3; k++) {
                const size_t idx = prim.indices ? cgltf_accessor_read_index(prim.indices, ii + k) : ii + k;
                tri[k] = static_cast<uint32_t>(baseVertex + idx);
            }
            indices.push_back(tri[0]);
            indices.push_back(flip ? tri[2] : tri[1]);
            indices.push_back(flip ? tri[1] : tri[2]);
        }
    }

    // Build GPU geometry + materials from parsed glTF data (takes ownership of `data`).
    // Walks the default scene's node hierarchy so node transforms are applied.
    // The ResourceManager base path must already point at the model's directory.
    bool buildModelFromGltf(cgltf_data* data) {
        WGPUDevice device = ctx_.device();

        releaseModelTextures();

        std::vector<float> vertices;
        std::vector<uint32_t> indices;

        struct PrimitiveInfo {
            uint32_t firstIndex;
            uint32_t indexCount;
            const cgltf_material* material;
            bool doubleSided;
        };
        std::vector<PrimitiveInfo> primitiveInfos;

        modelMin_ = glm::vec3(FLT_MAX);
        modelMax_ = glm::vec3(-FLT_MAX);

        auto addMesh = [&](const cgltf_mesh& mesh, const glm::mat4& world) {
            for (size_t pi = 0; pi < mesh.primitives_count; pi++) {
                const cgltf_primitive& prim = mesh.primitives[pi];
                if (prim.type != cgltf_primitive_type_triangles) continue;

                const uint32_t firstIndex = static_cast<uint32_t>(indices.size());
                appendGltfPrimitive(prim, world, vertices, indices, modelMin_, modelMax_);
                const uint32_t indexCount = static_cast<uint32_t>(indices.size()) - firstIndex;
                if (indexCount == 0) continue;

                const bool doubleSided = prim.material && prim.material->double_sided;
                primitiveInfos.push_back({firstIndex, indexCount, prim.material, doubleSided});
            }
        };

        const cgltf_scene* scene = data->scene ? data->scene
                                 : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);
        if (scene) {
            auto visit = [&](auto& self, const cgltf_node* node) -> void {
                if (node->mesh) {
                    float m[16];
                    cgltf_node_transform_world(node, m);
                    addMesh(*node->mesh, glm::make_mat4(m));
                }
                for (size_t ci = 0; ci < node->children_count; ci++) {
                    self(self, node->children[ci]);
                }
            };
            for (size_t ni = 0; ni < scene->nodes_count; ni++) {
                visit(visit, scene->nodes[ni]);
            }
        } else {
            // No scene graph: raw meshes with identity transform
            for (size_t mi = 0; mi < data->meshes_count; mi++) {
                addMesh(data->meshes[mi], glm::mat4(1.0f));
            }
        }

        // Create material bind groups (before freeing cgltf data - materials point into it).
        // Indices already include the vertex offset, so baseVertex is 0.
        printf("Loading %zu primitives with materials...\n", primitiveInfos.size());
        for (const auto& info : primitiveInfos) {
            Primitive p;
            p.firstIndex = info.firstIndex;
            p.indexCount = info.indexCount;
            p.baseVertex = 0;
            p.materialBindGroup = createMaterialBindGroupForMaterial(info.material);
            p.doubleSided = info.doubleSided;
            primitives_.push_back(p);
        }
        printf("Loaded %zu textures into cache\n", textureCache_.size());
        hasModelTextures_ = true;

        cgltf_free(data);

        if (vertices.empty() || indices.empty()) {
            printf("No geometry found in model\n");
            return false;
        }

        // Calculate tangents if not provided (for models without tangent data)
        bool needsTangents = false;
        for (size_t i = 8; i < vertices.size(); i += 11) {
            if (vertices[i] == 1.0f && vertices[i+1] == 0.0f && vertices[i+2] == 0.0f) {
                needsTangents = true;
                break;
            }
        }

        if (needsTangents) {
            std::vector<glm::vec3> tangents(vertices.size() / 11, glm::vec3(0));
            std::vector<int> tangentCounts(vertices.size() / 11, 0);

            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                uint32_t i0 = indices[i], i1 = indices[i+1], i2 = indices[i+2];

                glm::vec3 p0(vertices[i0*11+0], vertices[i0*11+1], vertices[i0*11+2]);
                glm::vec3 p1(vertices[i1*11+0], vertices[i1*11+1], vertices[i1*11+2]);
                glm::vec3 p2(vertices[i2*11+0], vertices[i2*11+1], vertices[i2*11+2]);

                glm::vec2 uv0(vertices[i0*11+6], vertices[i0*11+7]);
                glm::vec2 uv1(vertices[i1*11+6], vertices[i1*11+7]);
                glm::vec2 uv2(vertices[i2*11+6], vertices[i2*11+7]);

                glm::vec3 t = calculateTangent(p0, p1, p2, uv0, uv1, uv2);
                tangents[i0] += t; tangentCounts[i0]++;
                tangents[i1] += t; tangentCounts[i1]++;
                tangents[i2] += t; tangentCounts[i2]++;
            }

            for (size_t i = 0; i < tangents.size(); i++) {
                if (tangentCounts[i] > 0) {
                    glm::vec3 t = glm::normalize(tangents[i]);
                    vertices[i*11+8] = t.x;
                    vertices[i*11+9] = t.y;
                    vertices[i*11+10] = t.z;
                }
            }
        }

        modelCenter_ = (modelMin_ + modelMax_) * 0.5f;
        float extent = glm::length(modelMax_ - modelMin_);
        modelScale_ = 5.0f / extent;

        printf("Loaded model: %zu vertices, %zu indices\n", vertices.size() / 11, indices.size());
        printf("Bounds: (%.2f, %.2f, %.2f) to (%.2f, %.2f, %.2f)\n",
               modelMin_.x, modelMin_.y, modelMin_.z, modelMax_.x, modelMax_.y, modelMax_.z);

        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = vertices.size() * sizeof(float);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices.data(), vbDesc.size);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices.size() * sizeof(uint32_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), indexBuffer_, 0, indices.data(), ibDesc.size);

        totalVertices_ = vertices.size() / 11;
        indexCount_ = indices.size();
        useIndexBuffer_ = true;
        hasLoadedModel_ = true;
        firefliesInitialized_ = false;  // re-place fireflies for the new bounds

        // Near/far planes relative to model size
        nearPlane_ = extent * 0.001f;
        farPlane_ = extent * 10.0f;
        return true;
    }

    // Orbit camera framing the whole model (used for objects such as the helmet)
    void frameModelWithOrbitCamera() {
        const float extent = glm::length(modelMax_ - modelMin_);
        fpsCameraEnabled_ = false;
        orbitControls_.setTarget(modelCenter_);
        orbitControls_.setDistance(extent * 1.2f);
        orbitControls_.setPitch(0.2f);
        orbitControls_.setYaw(0.0f);
    }

    bool loadGltfModel(const std::string& path) {
        cgltf_options options = {};
        cgltf_data* data = nullptr;

        if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success) {
            printf("Failed to parse glTF: %s\n", path.c_str());
            return false;
        }
        if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success) {
            printf("Failed to load glTF buffers\n");
            cgltf_free(data);
            return false;
        }

        // Textures are resolved relative to the model directory
        resources_.setBasePath(std::filesystem::path(path).parent_path().string());
        embeddedTextureDir_.clear();

        if (!buildModelFromGltf(data)) return false;

        const float extent = glm::length(modelMax_ - modelMin_);
        // Small single objects (e.g. a helmet) are viewed from outside with the orbit
        // camera; a walk-through FPS camera only makes sense for scene-sized models
        constexpr float kSceneExtentThreshold = 20.0f;
        if (extent < kSceneExtentThreshold) {
            frameModelWithOrbitCamera();
            return true;
        }

        orbitControls_.setTarget(modelCenter_);
        orbitControls_.setDistance(extent * 0.5f);
        orbitControls_.setPitch(0.3f);
        orbitControls_.setYaw(0.5f);

        // FPS camera at eye level inside the scene
        fpsPosition_ = glm::vec3(modelCenter_.x, modelMin_.y + extent * 0.05f, modelCenter_.z);
        fpsYaw_ = 0.0f;
        fpsPitch_ = 0.0f;
        return true;
    }

    // Load a glTF model + its .bin buffer from embedded resources (res://<dir>/...)
    bool loadEmbeddedGltf(const std::string& dir, const std::string& gltfName, const std::string& binName) {
        gltfData_ = resources_.loadData("res://" + dir + "/" + gltfName);
        if (!gltfData_) return false;

        cgltf_options options = {};
        cgltf_data* data = nullptr;
        if (cgltf_parse(&options, gltfData_->data(), gltfData_->size(), &data) != cgltf_result_success) {
            return false;
        }

        binData_ = resources_.loadData("res://" + dir + "/" + binName);
        if (!binData_ || data->buffers_count == 0) {
            cgltf_free(data);
            return false;
        }
        // Point cgltf at the embedded buffer data
        data->buffers[0].data = const_cast<void*>(binData_->data());
        data->buffers[0].data_free_method = cgltf_data_free_method_none;

        // Textures resolve relative to the embedded directory
        // (.basis URIs fall back to embedded .jpg via loadTextureWithFallback)
        embeddedTextureDir_ = "res://" + dir + "/";
        return buildModelFromGltf(data);
    }

    // Sponza: downloaded at configure time (cmake/FetchSponza.cmake), or embedded if present
    bool loadSponza() {
        if (!sponzaPath_.empty()) return loadGltfModel(sponzaPath_);
#ifdef MGFX_SPONZA_GLTF_PATH
        if (std::filesystem::exists(MGFX_SPONZA_GLTF_PATH) && loadGltfModel(MGFX_SPONZA_GLTF_PATH)) {
            return true;
        }
#endif
        return loadEmbeddedGltf("Sponza", "Sponza.gltf", "Sponza.bin");
    }

    // Default scene: Sponza if available, otherwise the embedded DamagedHelmet
    bool loadDefaultScene() {
        if (loadSponza()) {
            fpsCameraEnabled_ = true;
            const float extent = glm::length(modelMax_ - modelMin_);
            orbitControls_.setTarget(modelCenter_);
            orbitControls_.setDistance(extent * 0.5f);
            orbitControls_.setPitch(0.3f);
            orbitControls_.setYaw(0.5f);

            // FPS camera at eye level, looking down the length of the atrium.
            // Scale-independent: the Khronos Sponza is in metres (~12.5 tall), the
            // original Crytek release in centimetres.
            const float eyeHeight = (modelMax_.y - modelMin_.y) * 0.14f;  // ~1.7 m
            fpsMoveSpeed_ = extent * 0.12f;                                  // ~5 m/s
            fpsPosition_ = glm::vec3(modelCenter_.x, modelMin_.y + eyeHeight, modelCenter_.z);
            fpsYaw_ = 1.57f;
            fpsPitch_ = 0.0f;
            return true;
        }

        if (!sponzaPath_.empty()) return false; // Native Sponza hosts report a missing scene.

        if (loadEmbeddedGltf("DamagedHelmet", "DamagedHelmet.gltf", "DamagedHelmet.bin")) {
            frameModelWithOrbitCamera();
            return true;
        }

        printf("Deferred Rendering: no embedded scene available\n");
        return false;
    }

    void openModelDialog() {
        if (!dialogs_) {
            dialogs_ = std::make_unique<mgfx::dialogs::DialogContext>(nullptr);
        }
        auto path = dialogs_->promptForFile(
            mgfx::dialogs::FileDialogMode::Open,
            "gltf;glb",
            std::filesystem::path{}
        );
        if (path.has_value()) {
            loadGltfModel(path->string());
        }
    }

    void createShadowResources() {
        WGPUDevice device = ctx_.device();

        // Shadow map texture array (2 layers for 2 cascades)
        WGPUTextureDescriptor shadowDesc = {};
        shadowDesc.size = {kShadowMapSize, kShadowMapSize, kNumCascades};
        shadowDesc.format = WGPUTextureFormat_Depth32Float;
        shadowDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        shadowDesc.dimension = WGPUTextureDimension_2D;
        shadowDesc.mipLevelCount = 1;
        shadowDesc.sampleCount = 1;
        shadowMapTexture_ = wgpuDeviceCreateTexture(device, &shadowDesc);

        // Create per-layer views for rendering to each cascade
        for (int i = 0; i < kNumCascades; ++i) {
            WGPUTextureViewDescriptor viewDesc = {};
            viewDesc.format = WGPUTextureFormat_Depth32Float;
            viewDesc.dimension = WGPUTextureViewDimension_2D;
            viewDesc.baseMipLevel = 0;
            viewDesc.mipLevelCount = 1;
            viewDesc.baseArrayLayer = static_cast<uint32_t>(i);
            viewDesc.arrayLayerCount = 1;
            shadowMapViews_[i] = wgpuTextureCreateView(shadowMapTexture_, &viewDesc);
        }

        // Create array view for sampling all cascades
        WGPUTextureViewDescriptor arrayViewDesc = {};
        arrayViewDesc.format = WGPUTextureFormat_Depth32Float;
        arrayViewDesc.dimension = WGPUTextureViewDimension_2DArray;
        arrayViewDesc.baseMipLevel = 0;
        arrayViewDesc.mipLevelCount = 1;
        arrayViewDesc.baseArrayLayer = 0;
        arrayViewDesc.arrayLayerCount = kNumCascades;
        shadowMapArrayView_ = wgpuTextureCreateView(shadowMapTexture_, &arrayViewDesc);

        // Comparison sampler for shadow mapping
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.compare = WGPUCompareFunction_Less;
        samplerDesc.maxAnisotropy = 1;
        shadowSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createShadowPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

// Same per-material group as the G-buffer pass (only albedo alpha is used)
@group(1) @binding(0) var texSampler: sampler;
@group(1) @binding(1) var albedoTex: texture_2d<f32>;

struct MaterialParams {
    baseColorFactor: vec4f,
    metallicFactor: f32,
    roughnessFactor: f32,
    alphaCutoff: f32,     // < 0 for opaque materials
    hasMetallicRoughnessTexture: f32,
}
@group(1) @binding(4) var<uniform> material: MaterialParams;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
    @location(3) tangent: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(in.position, 1.0);
    out.uv = in.uv;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) {
    // Alpha-masked geometry (foliage) must not cast solid shadows
    if (textureSample(albedoTex, texSampler, in.uv).a * material.baseColorFactor.a < material.alphaCutoff) {
        discard;
    }
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUVertexAttribute attributes[4] = {};
        attributes[0].format = WGPUVertexFormat_Float32x3;
        attributes[0].offset = 0;
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x3;
        attributes[1].offset = 12;
        attributes[1].shaderLocation = 1;
        attributes[2].format = WGPUVertexFormat_Float32x2;
        attributes[2].offset = 24;
        attributes[2].shaderLocation = 2;
        attributes[3].format = WGPUVertexFormat_Float32x3;
        attributes[3].offset = 32;
        attributes[3].shaderLocation = 3;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = kVertexStride;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 4;
        vertexLayout.attributes = attributes;

        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        shadowBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUBindGroupLayout shadowLayouts[2] = {shadowBindGroupLayout_, materialBindGroupLayout_};
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 2;
        pipelineLayoutDesc.bindGroupLayouts = shadowLayouts;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUFragmentState shadowFragment = {};
        shadowFragment.module = shaderModule;
        shadowFragment.entryPoint = toStringView("fs_main");
        shadowFragment.targetCount = 0;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth32Float;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthStencil;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &shadowFragment;

        shadowPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Double-sided materials (e.g. foliage cards) cast shadows from both faces
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        shadowPipelineDoubleSided_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = shadowUniformBuffer_;
        bindEntry.size = 64;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = shadowBindGroupLayout_;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindEntry;
        shadowBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void renderShadowPass(int cascade) {
        // Upload shadow matrix for this cascade
        wgpuQueueWriteBuffer(ctx_.queue(), shadowUniformBuffer_, 0,
                             glm::value_ptr(cascadeMatrices_[cascade]), 64);

        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = shadowMapViews_[cascade];
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 0;
        passDesc.colorAttachments = nullptr;
        passDesc.depthStencilAttachment = &depthAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, shadowPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, shadowBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, totalVertices_ * kVertexStride);

        if (useIndexBuffer_ && indexBuffer_) {
            wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint32, 0, indexCount_ * sizeof(uint32_t));
            // Material bind group supplies albedo alpha for alpha-tested shadows
            // Note: baseVertex is already baked into indices, so pass 0
            WGPURenderPipeline current = shadowPipeline_;
            for (const auto& prim : primitives_) {
                if (!prim.materialBindGroup) continue;
                WGPURenderPipeline pipeline = prim.doubleSided ? shadowPipelineDoubleSided_ : shadowPipeline_;
                if (pipeline != current) {
                    wgpuRenderPassEncoderSetPipeline(pass, pipeline);
                    current = pipeline;
                }
                wgpuRenderPassEncoderSetBindGroup(pass, 1, prim.materialBindGroup, 0, nullptr);
                wgpuRenderPassEncoderDrawIndexed(pass, prim.indexCount, 1, prim.firstIndex, 0, 0);
            }
        } else if (!primitives_.empty() && primitives_[0].materialBindGroup) {
            // Only render shadow casters (cube, not plane for clearer shadows)
            wgpuRenderPassEncoderSetBindGroup(pass, 1, primitives_[0].materialBindGroup, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, kNumCubeVertices, 1, 0, 0);
        }
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void createGBufferResources() {
        WGPUDevice device = ctx_.device();

        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // G-Buffer: Normal + Metallic + Roughness
        WGPUTextureDescriptor normalDesc = {};
        normalDesc.size = {textureWidth_, textureHeight_, 1};
        normalDesc.format = WGPUTextureFormat_RGBA16Float;
        normalDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        normalDesc.dimension = WGPUTextureDimension_2D;
        normalDesc.mipLevelCount = 1;
        normalDesc.sampleCount = 1;
        gBufferNormalMetallic_ = wgpuDeviceCreateTexture(device, &normalDesc);

        WGPUTextureViewDescriptor normalViewDesc = {};
        normalViewDesc.format = WGPUTextureFormat_RGBA16Float;
        normalViewDesc.dimension = WGPUTextureViewDimension_2D;
        normalViewDesc.mipLevelCount = 1;
        normalViewDesc.arrayLayerCount = 1;
        gBufferNormalMetallicView_ = wgpuTextureCreateView(gBufferNormalMetallic_, &normalViewDesc);

        // G-Buffer: Albedo
        WGPUTextureDescriptor albedoDesc = {};
        albedoDesc.size = {textureWidth_, textureHeight_, 1};
        albedoDesc.format = WGPUTextureFormat_RGBA8UnormSrgb;  // avoids banding in dark linear values
        albedoDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        albedoDesc.dimension = WGPUTextureDimension_2D;
        albedoDesc.mipLevelCount = 1;
        albedoDesc.sampleCount = 1;
        gBufferAlbedo_ = wgpuDeviceCreateTexture(device, &albedoDesc);

        WGPUTextureViewDescriptor albedoViewDesc = {};
        albedoViewDesc.format = WGPUTextureFormat_RGBA8UnormSrgb;
        albedoViewDesc.dimension = WGPUTextureViewDimension_2D;
        albedoViewDesc.mipLevelCount = 1;
        albedoViewDesc.arrayLayerCount = 1;
        gBufferAlbedoView_ = wgpuTextureCreateView(gBufferAlbedo_, &albedoViewDesc);

        // G-Buffer: Depth + Stencil
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {textureWidth_, textureHeight_, 1};
        depthDesc.format = WGPUTextureFormat_Depth24PlusStencil8;
        depthDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        depthDesc.dimension = WGPUTextureDimension_2D;
        depthDesc.mipLevelCount = 1;
        depthDesc.sampleCount = 1;
        gBufferDepthStencil_ = wgpuDeviceCreateTexture(device, &depthDesc);

        WGPUTextureViewDescriptor depthViewDesc = {};
        depthViewDesc.format = WGPUTextureFormat_Depth24PlusStencil8;
        depthViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthViewDesc.mipLevelCount = 1;
        depthViewDesc.arrayLayerCount = 1;
        depthViewDesc.aspect = WGPUTextureAspect_All;
        gBufferDepthStencilView_ = wgpuTextureCreateView(gBufferDepthStencil_, &depthViewDesc);

        // Output texture
        WGPUTextureDescriptor outputDesc = {};
        outputDesc.size = {textureWidth_, textureHeight_, 1};
        outputDesc.format = kHdrFormat;  // HDR: tonemapped + gamma-encoded in the final blit
        outputDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        outputDesc.dimension = WGPUTextureDimension_2D;
        outputDesc.mipLevelCount = 1;
        outputDesc.sampleCount = 1;
        outputTexture_ = wgpuDeviceCreateTexture(device, &outputDesc);

        WGPUTextureViewDescriptor outputViewDesc = {};
        outputViewDesc.format = kHdrFormat;
        outputViewDesc.dimension = WGPUTextureViewDimension_2D;
        outputViewDesc.mipLevelCount = 1;
        outputViewDesc.arrayLayerCount = 1;
        outputTextureView_ = wgpuTextureCreateView(outputTexture_, &outputViewDesc);

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Nearest;
        samplerDesc.minFilter = WGPUFilterMode_Nearest;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Tiled lighting: calculate tile counts and create tile buffer
        numTilesX_ = (textureWidth_ + kTileSize - 1) / kTileSize;
        numTilesY_ = (textureHeight_ + kTileSize - 1) / kTileSize;
        uint32_t totalTiles = numTilesX_ * numTilesY_;

        // Release old tile buffer if it exists
        if (tileLightIndicesBuffer_) {
            wgpuBufferRelease(tileLightIndicesBuffer_);
        }

        // Tile light indices buffer: each tile has (count + kMaxLightsPerTile indices)
        // Format: [tile0_count, tile0_indices[128], tile1_count, tile1_indices[128], ...]
        uint32_t bytesPerTile = sizeof(uint32_t) * (1 + kMaxLightsPerTile);
        WGPUBufferDescriptor tileDesc = {};
        tileDesc.size = bytesPerTile * totalTiles;
        tileDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        tileLightIndicesBuffer_ = wgpuDeviceCreateBuffer(device, &tileDesc);
    }

    void createGBufferPipeline() {
        WGPUDevice device = ctx_.device();

        // G-Buffer shader with two bind groups:
        // Group 0: Per-frame uniforms (shared across all primitives)
        // Group 1: Per-material textures (one bind group per primitive)
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    view: mat4x4f,
    invProj: mat4x4f,
    invView: mat4x4f,
    camPos: vec4f,
    lightDir: vec4f,
    cascadeSplits: vec4f,
    shadowMatrix0: mat4x4f,
    shadowMatrix1: mat4x4f,
    prevMvp: mat4x4f,          // Previous frame MVP (unjittered) for velocity
    currMvpNoJitter: mat4x4f,  // Current frame MVP (unjittered) for velocity
}

// Group 0: Per-frame data (shared)
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

// Group 1: Per-material data (changes per primitive)
@group(1) @binding(0) var texSampler: sampler;
@group(1) @binding(1) var albedoTex: texture_2d<f32>;
@group(1) @binding(2) var normalTex: texture_2d<f32>;
@group(1) @binding(3) var metallicRoughnessTex: texture_2d<f32>;

struct MaterialParams {
    baseColorFactor: vec4f,
    metallicFactor: f32,
    roughnessFactor: f32,
    alphaCutoff: f32,     // < 0 for opaque materials
    hasMetallicRoughnessTexture: f32,
}
@group(1) @binding(4) var<uniform> material: MaterialParams;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
    @location(3) tangent: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
    @location(3) tangent: vec3f,
    @location(4) currClipPos: vec4f,  // Current frame clip position
    @location(5) prevClipPos: vec4f,  // Previous frame clip position
}

struct GBufferOutput {
    @location(0) normalMetallicRoughness: vec4f,
    @location(1) albedo: vec4f,
    @location(2) velocity: vec2f,  // Motion vector
}

fn encodeNormal(n: vec3f) -> vec2f {
    let norm = n / (abs(n.x) + abs(n.y) + abs(n.z));
    if (norm.z < 0.0) {
        return (1.0 - abs(norm.yx)) * vec2f(
            select(-1.0, 1.0, norm.x >= 0.0),
            select(-1.0, 1.0, norm.y >= 0.0)
        );
    }
    return norm.xy;
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;
    let currClip = uniforms.mvp * vec4f(in.position, 1.0);
    let prevClip = uniforms.prevMvp * vec4f(in.position, 1.0);
    out.position = currClip;
    let currClipNoJitter = uniforms.currMvpNoJitter * vec4f(in.position, 1.0);
    out.worldPos = in.position;
    out.normal = normalize(in.normal);
    out.uv = in.uv;
    out.tangent = normalize(in.tangent);
    out.currClipPos = currClipNoJitter;
    out.prevClipPos = prevClip;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> GBufferOutput {
    var out: GBufferOutput;

    // Sample textures
    let albedoSample = textureSample(albedoTex, texSampler, in.uv);

    // Alpha masking (glTF alphaMode MASK) - discard transparent pixels (foliage/plants)
    if (albedoSample.a * material.baseColorFactor.a < material.alphaCutoff) {
        discard;
    }

    let normalSample = textureSample(normalTex, texSampler, in.uv);
    let mrSample = textureSample(metallicRoughnessTex, texSampler, in.uv);

    // Use albedo from texture (gamma correct from sRGB)
    let albedo = pow(albedoSample.rgb, vec3f(2.2)) * material.baseColorFactor.rgb;

    // Normal mapping with TBN
    let N = normalize(in.normal);
    let T = normalize(in.tangent);
    let B = cross(N, T);
    let TBN = mat3x3f(T, B, N);

    // Decode normal from texture (stored as 0-1, convert to -1 to 1)
    var normalTS = normalSample.rgb * 2.0 - 1.0;
    // If texture is default (128,128,255), normalTS will be (0,0,1) pointing straight out
    let worldNormal = normalize(TBN * normalTS);

    let encodedNormal = encodeNormal(worldNormal);

    // glTF metallic-roughness: B=metallic, G=roughness
    let hasMR = material.hasMetallicRoughnessTexture > 0.5;
    let metallic = select(1.0, mrSample.b, hasMR) * material.metallicFactor;
    let roughness = clamp(select(1.0, mrSample.g, hasMR) * material.roughnessFactor, 0.04, 1.0);

    out.normalMetallicRoughness = vec4f(encodedNormal, metallic, roughness);
    out.albedo = vec4f(albedo, 1.0);

    // Compute velocity (motion vector) from current and previous clip positions
    // Convert clip space to NDC (divide by w)
    let currNDC = in.currClipPos.xy / in.currClipPos.w;
    let prevNDC = in.prevClipPos.xy / in.prevClipPos.w;
    // Velocity in texture UV units (NDC y is up, UV v is down)
    out.velocity = (currNDC - prevNDC) * vec2f(0.5, -0.5);

    return out;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUVertexAttribute attributes[4] = {};
        attributes[0].format = WGPUVertexFormat_Float32x3;
        attributes[0].offset = 0;
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x3;
        attributes[1].offset = 12;
        attributes[1].shaderLocation = 1;
        attributes[2].format = WGPUVertexFormat_Float32x2;
        attributes[2].offset = 24;
        attributes[2].shaderLocation = 2;
        attributes[3].format = WGPUVertexFormat_Float32x3;
        attributes[3].offset = 32;
        attributes[3].shaderLocation = 3;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = kVertexStride;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 4;
        vertexLayout.attributes = attributes;

        // Group 0 layout: Per-frame uniforms
        WGPUBindGroupLayoutEntry uniformLayoutEntry = {};
        uniformLayoutEntry.binding = 0;
        uniformLayoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        uniformLayoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor uniformLayoutDesc = {};
        uniformLayoutDesc.entryCount = 1;
        uniformLayoutDesc.entries = &uniformLayoutEntry;
        gBufferBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &uniformLayoutDesc);

        // Group 1 layout: Per-material textures
        WGPUBindGroupLayoutEntry materialLayoutEntries[5] = {};
        // Binding 0: Sampler
        materialLayoutEntries[0].binding = 0;
        materialLayoutEntries[0].visibility = WGPUShaderStage_Fragment;
        materialLayoutEntries[0].sampler.type = WGPUSamplerBindingType_Filtering;
        // Binding 1: Albedo texture
        materialLayoutEntries[1].binding = 1;
        materialLayoutEntries[1].visibility = WGPUShaderStage_Fragment;
        materialLayoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        materialLayoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        // Binding 2: Normal texture
        materialLayoutEntries[2].binding = 2;
        materialLayoutEntries[2].visibility = WGPUShaderStage_Fragment;
        materialLayoutEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
        materialLayoutEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;
        // Binding 3: Metallic-roughness texture
        materialLayoutEntries[3].binding = 3;
        materialLayoutEntries[3].visibility = WGPUShaderStage_Fragment;
        materialLayoutEntries[3].texture.sampleType = WGPUTextureSampleType_Float;
        materialLayoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;
        // Binding 4: glTF material factors (base color, metallic, roughness, alpha cutoff)
        materialLayoutEntries[4].binding = 4;
        materialLayoutEntries[4].visibility = WGPUShaderStage_Fragment;
        materialLayoutEntries[4].buffer.type = WGPUBufferBindingType_Uniform;
        materialLayoutEntries[4].buffer.minBindingSize = sizeof(MaterialParams);

        WGPUBindGroupLayoutDescriptor materialLayoutDesc = {};
        materialLayoutDesc.entryCount = 5;
        materialLayoutDesc.entries = materialLayoutEntries;
        materialBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &materialLayoutDesc);

        // Pipeline layout with both bind groups
        WGPUBindGroupLayout layouts[2] = {gBufferBindGroupLayout_, materialBindGroupLayout_};
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 2;
        pipelineLayoutDesc.bindGroupLayouts = layouts;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTargets[3] = {};
        colorTargets[0].format = WGPUTextureFormat_RGBA16Float;  // normalMetallicRoughness
        colorTargets[0].writeMask = WGPUColorWriteMask_All;
        colorTargets[1].format = WGPUTextureFormat_RGBA8UnormSrgb;   // albedo (linear in shader)
        colorTargets[1].writeMask = WGPUColorWriteMask_All;
        colorTargets[2].format = WGPUTextureFormat_RG16Float;    // velocity
        colorTargets[2].writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 3;
        fragment.targets = colorTargets;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24PlusStencil8;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.depthStencil = &depthStencil;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        gBufferPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Create double-sided pipeline variant (for foliage/plants)
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        gBufferPipelineDoubleSided_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Create default textures (used for primitives without certain texture maps)
        createSinglePixelTexture(180, 180, 180, 255, &defaultAlbedo_.texture, &defaultAlbedo_.view);
        createSinglePixelTexture(128, 128, 255, 255, &defaultNormal_.texture, &defaultNormal_.view);
        createSinglePixelTexture(0, 128, 0, 255, &defaultMetallicRoughness_.texture, &defaultMetallicRoughness_.view);

        // Create sampler (shared by all materials)
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        modelSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Create the per-frame uniform bind group (Group 0)
        WGPUBindGroupEntry uniformEntry = {};
        uniformEntry.binding = 0;
        uniformEntry.buffer = uniformBuffer_;
        uniformEntry.size = kFrameUniformSize;

        WGPUBindGroupDescriptor uniformBindGroupDesc = {};
        uniformBindGroupDesc.layout = gBufferBindGroupLayout_;
        uniformBindGroupDesc.entryCount = 1;
        uniformBindGroupDesc.entries = &uniformEntry;
        gBufferBindGroup_ = wgpuDeviceCreateBindGroup(device, &uniformBindGroupDesc);

        // Create a default material bind group for built-in geometry
        createDefaultPrimitive();

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createLightCullingPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct CullingUniforms {
    invProj: mat4x4f,
    view: mat4x4f,
    screenSize: vec2f,
    tileCount: vec2u,
    nearPlane: f32,
    farPlane: f32,
    numLights: u32,
    padding: u32,
}

struct Light {
    position: vec4f,
    color: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: CullingUniforms;
@group(0) @binding(1) var<storage, read> lights: array<Light>;
@group(0) @binding(2) var<storage, read_write> tileLightIndices: array<u32>;
@group(0) @binding(3) var depthTexture: texture_depth_2d;

const TILE_SIZE: u32 = 16u;
const MAX_LIGHTS_PER_TILE: u32 = 128u;

// Convert screen-space position to view-space
fn screenToView(screenPos: vec2f, depth: f32) -> vec3f {
    let ndc = vec4f(
        screenPos.x / uniforms.screenSize.x * 2.0 - 1.0,
        (1.0 - screenPos.y / uniforms.screenSize.y) * 2.0 - 1.0,
        depth,
        1.0
    );
    let viewPos = uniforms.invProj * ndc;
    return viewPos.xyz / viewPos.w;
}

// Compute frustum planes for a tile (in view space)
fn computeTileFrustum(tileX: u32, tileY: u32) -> array<vec4f, 4> {
    let minX = f32(tileX * TILE_SIZE);
    let maxX = f32((tileX + 1u) * TILE_SIZE);
    let minY = f32(tileY * TILE_SIZE);
    let maxY = f32((tileY + 1u) * TILE_SIZE);

    // Get corners in view space (at far plane)
    let tl = screenToView(vec2f(minX, minY), 1.0);
    let tr = screenToView(vec2f(maxX, minY), 1.0);
    let bl = screenToView(vec2f(minX, maxY), 1.0);
    let br = screenToView(vec2f(maxX, maxY), 1.0);

    // Plane normals pointing into the tile (right-handed view space, camera looks down -Z)
    var planes: array<vec4f, 4>;
    planes[0] = vec4f(normalize(cross(bl, tl)), 0.0);  // Left
    planes[1] = vec4f(normalize(cross(tr, br)), 0.0);  // Right
    planes[2] = vec4f(normalize(cross(tl, tr)), 0.0);  // Top
    planes[3] = vec4f(normalize(cross(br, bl)), 0.0);  // Bottom
    return planes;
}

// Test if a sphere intersects the tile frustum
fn sphereInFrustum(center: vec3f, radius: f32, planes: array<vec4f, 4>) -> bool {
    for (var i = 0u; i < 4u; i++) {
        let dist = dot(planes[i].xyz, center);
        if (dist < -radius) {
            return false;
        }
    }
    return true;
}

@compute @workgroup_size(1, 1, 1)
fn main(@builtin(global_invocation_id) globalId: vec3u) {
    let tileX = globalId.x;
    let tileY = globalId.y;

    if (tileX >= uniforms.tileCount.x || tileY >= uniforms.tileCount.y) {
        return;
    }

    let tileIndex = tileY * uniforms.tileCount.x + tileX;
    let tileOffset = tileIndex * (1u + MAX_LIGHTS_PER_TILE);

    // Compute tile frustum
    let frustum = computeTileFrustum(tileX, tileY);

    // Cull lights against this tile
    var lightCount: u32 = 0u;
    for (var i = 0u; i < uniforms.numLights && lightCount < MAX_LIGHTS_PER_TILE; i++) {
        let light = lights[i];
        let lightRadius = light.position.w;  // light range (attenuation reaches 0 there)

        // Tile planes are in view space, so test the light in view space too
        let lightViewPos = (uniforms.view * vec4f(light.position.xyz, 1.0)).xyz;
        if (lightViewPos.z - lightRadius > 0.0) {
            continue;  // entirely behind the camera
        }

        if (sphereInFrustum(lightViewPos, lightRadius, frustum)) {
            tileLightIndices[tileOffset + 1u + lightCount] = i;
            lightCount++;
        }
    }

    // Store light count for this tile
    tileLightIndices[tileOffset] = lightCount;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[4] = {};
        // Binding 0: Culling uniforms
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Compute;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
        // Binding 1: All lights (storage, read-only)
        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Compute;
        layoutEntries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        // Binding 2: Tile light indices (storage, read-write)
        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Compute;
        layoutEntries[2].buffer.type = WGPUBufferBindingType_Storage;
        // Binding 3: Depth texture
        layoutEntries[3].binding = 3;
        layoutEntries[3].visibility = WGPUShaderStage_Compute;
        layoutEntries[3].texture.sampleType = WGPUTextureSampleType_Depth;
        layoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 4;
        layoutDesc.entries = layoutEntries;
        lightCullingBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &lightCullingBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.compute.module = shaderModule;
        pipelineDesc.compute.entryPoint = toStringView("main");

        lightCullingPipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createLightCullingBindGroup() {
        WGPUDevice device = ctx_.device();

        // Release old bind group if it exists
        if (lightCullingBindGroup_) {
            wgpuBindGroupRelease(lightCullingBindGroup_);
            lightCullingBindGroup_ = nullptr;
        }

        // Create depth-only view for compute shader
        WGPUTextureViewDescriptor depthOnlyViewDesc = {};
        depthOnlyViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthOnlyViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthOnlyViewDesc.aspect = WGPUTextureAspect_DepthOnly;
        depthOnlyViewDesc.mipLevelCount = 1;
        depthOnlyViewDesc.arrayLayerCount = 1;
        WGPUTextureView depthOnlyView = wgpuTextureCreateView(gBufferDepthStencil_, &depthOnlyViewDesc);

        WGPUBindGroupEntry entries[4] = {};
        // Binding 0: Culling uniforms
        entries[0].binding = 0;
        entries[0].buffer = lightCullingUniformBuffer_;
        entries[0].size = 256;

        // Binding 1: All lights (storage buffer)
        entries[1].binding = 1;
        entries[1].buffer = allLightsBuffer_;
        entries[1].size = sizeof(float) * kMaxTotalLights * 8;

        // Binding 2: Tile light indices (storage buffer)
        entries[2].binding = 2;
        entries[2].buffer = tileLightIndicesBuffer_;
        entries[2].size = sizeof(uint32_t) * (1 + kMaxLightsPerTile) * numTilesX_ * numTilesY_;

        // Binding 3: Depth texture
        entries[3].binding = 3;
        entries[3].textureView = depthOnlyView;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = lightCullingBindGroupLayout_;
        bindGroupDesc.entryCount = 4;
        bindGroupDesc.entries = entries;
        lightCullingBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuTextureViewRelease(depthOnlyView);
    }

    void runLightCulling(const glm::mat4& invProj) {
        if (!tiledLightingEnabled_ || !lightCullingPipeline_ || !lightCullingBindGroup_) {
            return;
        }

        WGPUDevice device = ctx_.device();
        WGPUQueue queue = ctx_.queue();

        // Update culling uniforms
        struct CullingUniforms {
            float invProj[16];
            float view[16];
            float screenSize[2];
            uint32_t tileCount[2];
            float nearPlane;
            float farPlane;
            uint32_t numLights;
            uint32_t padding;
        } cullingUniforms;

        std::memcpy(cullingUniforms.invProj, glm::value_ptr(invProj), 64);
        std::memcpy(cullingUniforms.view, glm::value_ptr(frameView_), 64);
        cullingUniforms.screenSize[0] = static_cast<float>(textureWidth_);
        cullingUniforms.screenSize[1] = static_cast<float>(textureHeight_);
        cullingUniforms.tileCount[0] = numTilesX_;
        cullingUniforms.tileCount[1] = numTilesY_;
        cullingUniforms.nearPlane = nearPlane_;
        cullingUniforms.farPlane = farPlane_;
        cullingUniforms.numLights = static_cast<uint32_t>(numTiledLights_);
        cullingUniforms.padding = 0;

        wgpuQueueWriteBuffer(queue, lightCullingUniformBuffer_, 0, &cullingUniforms, sizeof(cullingUniforms));

        // Create compute pass
        WGPUCommandEncoderDescriptor encoderDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &encoderDesc);

        WGPUComputePassDescriptor passDesc = {};
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, &passDesc);

        wgpuComputePassEncoderSetPipeline(pass, lightCullingPipeline_);
        wgpuComputePassEncoderSetBindGroup(pass, 0, lightCullingBindGroup_, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass, numTilesX_, numTilesY_, 1);

        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);

        WGPUCommandBufferDescriptor cmdDesc = {};
        WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdDesc);
        wgpuQueueSubmit(queue, 1, &cmdBuffer);

        wgpuCommandBufferRelease(cmdBuffer);
        wgpuCommandEncoderRelease(encoder);
    }

    void createLightingPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    view: mat4x4f,
    invProj: mat4x4f,
    invView: mat4x4f,
    camPos: vec4f,
    lightDir: vec4f,
    cascadeSplits: vec4f,
    shadowMatrix0: mat4x4f,
    shadowMatrix1: mat4x4f,
}

struct PointLight {
    position: vec4f,
    color: vec4f,
}

struct LightData {
    lights: array<PointLight, 16>,
    numLights: i32,
    ambient: f32,
    visualization: i32,
    shadowsEnabled: i32,
    shadowBias: f32,
    sunIntensity: f32,
    ssaoEnabled: i32,
    ssaoIntensity: f32,
    iblEnabled: i32,
    iblDiffuseIntensity: f32,
    iblSpecularIntensity: f32,
    tiledLightingEnabled: i32,
    skyIntensity: f32,   // scales sky background with time of day
}

struct TiledLightingUniforms {
    tileCountX: u32,
    tileCountY: u32,
    numLights: u32,
    padding: u32,
}

const TILE_SIZE: u32 = 16u;
const MAX_LIGHTS_PER_TILE: u32 = 128u;

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var<uniform> lightData: LightData;
@group(0) @binding(2) var gBufferNormal: texture_2d<f32>;
@group(0) @binding(3) var gBufferAlbedo: texture_2d<f32>;
@group(0) @binding(4) var gBufferDepth: texture_depth_2d;
@group(0) @binding(5) var shadowMap: texture_depth_2d_array;
@group(0) @binding(6) var shadowSampler: sampler_comparison;
@group(0) @binding(7) var texSampler: sampler;
@group(0) @binding(8) var ssaoTex: texture_2d<f32>;
@group(0) @binding(9) var envMap: texture_cube<f32>;
@group(0) @binding(10) var envSampler: sampler;
@group(0) @binding(11) var<storage, read> tiledLights: array<PointLight>;
@group(0) @binding(12) var<storage, read> tileLightIndices: array<u32>;
@group(0) @binding(13) var<uniform> tiledUniforms: TiledLightingUniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

fn decodeNormal(encoded: vec2f) -> vec3f {
    var n = vec3f(encoded.xy, 1.0 - abs(encoded.x) - abs(encoded.y));
    if (n.z < 0.0) {
        n = vec3f(
            (1.0 - abs(n.y)) * select(-1.0, 1.0, n.x >= 0.0),
            (1.0 - abs(n.x)) * select(-1.0, 1.0, n.y >= 0.0),
            n.z
        );
    }
    return normalize(n);
}

fn reconstructWorldPos(uv: vec2f, depth: f32) -> vec3f {
    let ndc = vec4f(uv * 2.0 - 1.0, depth, 1.0);
    let clipPos = vec4f(ndc.x, -ndc.y, ndc.z, 1.0);
    let viewPos = uniforms.invProj * clipPos;
    let viewPos3 = viewPos.xyz / viewPos.w;
    let worldPos = uniforms.invView * vec4f(viewPos3, 1.0);
    return worldPos.xyz;
}

// Compute view ray direction from screen UV (for skybox sampling)
fn getViewRay(uv: vec2f) -> vec3f {
    let ndc = vec4f(uv * 2.0 - 1.0, 1.0, 1.0);
    let clipPos = vec4f(ndc.x, -ndc.y, ndc.z, 1.0);
    let viewPos = uniforms.invProj * clipPos;
    let viewDir = uniforms.invView * vec4f(normalize(viewPos.xyz), 0.0);
    return normalize(viewDir.xyz);
}

fn getShadowCascade(viewZ: f32) -> i32 {
    if (viewZ < uniforms.cascadeSplits.x) {
        return 0;
    }
    return 1;
}

fn sampleShadowPCF(worldPos: vec3f, cascade: i32) -> f32 {
    var shadowMatrix: mat4x4f;
    if (cascade == 0) {
        shadowMatrix = uniforms.shadowMatrix0;
    } else {
        shadowMatrix = uniforms.shadowMatrix1;
    }

    let shadowPos = shadowMatrix * vec4f(worldPos, 1.0);
    let shadowCoord = shadowPos.xyz / shadowPos.w;

    // Convert to texture coordinates
    let uv = shadowCoord.xy * vec2f(0.5, -0.5) + 0.5;

    // Check bounds
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return 1.0;
    }

    let compareDepth = shadowCoord.z - lightData.shadowBias;

    // PCF 3x3
    let texelSize = 1.0 / 2048.0;
    var shadow = 0.0;
    for (var y = -1; y <= 1; y++) {
        for (var x = -1; x <= 1; x++) {
            let offset = vec2f(f32(x), f32(y)) * texelSize;
            shadow += textureSampleCompareLevel(shadowMap, shadowSampler, uv + offset, cascade, compareDepth);
        }
    }
    return shadow / 9.0;
}

// Scale-independent point light falloff: position.w holds the light's range.
// Smooth window reaches exactly 0 at the range (so tile culling by range is exact).
fn lightAttenuation(distance: f32, range: f32) -> f32 {
    let x = distance / max(range, 1e-4);
    let x2 = x * x;
    let window = clamp(1.0 - x2 * x2, 0.0, 1.0);
    return window * window / (1.0 + 25.0 * x2);
}

// Analytic approximation of the split-sum environment BRDF (Karis, "Physically
// Based Shading on Mobile")
fn envBRDFApprox(F0: vec3f, roughness: f32, NdotV: f32) -> vec3f {
    let c0 = vec4f(-1.0, -0.0275, -0.572, 0.022);
    let c1 = vec4f(1.0, 0.0425, 1.04, -0.04);
    let r = roughness * c0 + c1;
    let a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    let AB = vec2f(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

// Fresnel-Schlick approximation
fn fresnelSchlick(cosTheta: f32, F0: vec3f) -> vec3f {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Sample environment map for IBL
fn sampleEnvDiffuse(normal: vec3f) -> vec3f {
    return textureSample(envMap, envSampler, normal).rgb;
}

fn sampleEnvSpecular(R: vec3f, roughness: f32) -> vec3f {
    // Simple LOD approximation (no mipmaps in this simple version)
    return textureSample(envMap, envSampler, R).rgb;
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let texCoord = vec2i(in.uv * vec2f(textureDimensions(gBufferNormal)));

    let normalMetallicRoughness = textureLoad(gBufferNormal, texCoord, 0);
    let albedoData = textureLoad(gBufferAlbedo, texCoord, 0);
    let depth = textureLoad(gBufferDepth, texCoord, 0);

    let normal = decodeNormal(normalMetallicRoughness.xy);
    let metallic = normalMetallicRoughness.z;
    let roughness = normalMetallicRoughness.w;
    let albedo = albedoData.rgb;

    // Sample SSAO
    let ao = textureLoad(ssaoTex, texCoord, 0).r;

    // Compute view ray for skybox (needed before early returns for uniform control flow)
    let skyRay = getViewRay(in.uv);
    let skyColor = textureSample(envMap, envSampler, skyRay).rgb;

    // Compute world position and view direction early (needed for IBL pre-sampling)
    let worldPos = reconstructWorldPos(in.uv, depth);
    let viewDir = normalize(uniforms.camPos.xyz - worldPos);

    // Pre-sample IBL textures before any early returns (uniform control flow requirement)
    // We sample using the normal for diffuse and reflection direction for specular
    let iblDiffuseSample = textureSample(envMap, envSampler, normal).rgb;
    let R = reflect(-viewDir, normal);
    let iblSpecularSample = textureSample(envMap, envSampler, R).rgb;

    // Visualization modes
    if (lightData.visualization == 1) { return vec4f(albedo, 1.0); }
    if (lightData.visualization == 2) { return vec4f(normal * 0.5 + 0.5, 1.0); }
    if (lightData.visualization == 3) { return vec4f(vec3f(metallic), 1.0); }
    if (lightData.visualization == 4) { return vec4f(vec3f(roughness), 1.0); }
    if (lightData.visualization == 5) { return vec4f(vec3f(depth), 1.0); }
    if (lightData.visualization == 7) { return vec4f(vec3f(ao), 1.0); }

    // Render skybox for background pixels
    if (depth >= 1.0) {
        var finalSky = skyColor * lightData.skyIntensity;

        // Add sun disk
        let sunDir = -uniforms.lightDir.xyz;  // lightDir points toward light, sun is opposite
        let cosAngle = dot(skyRay, sunDir);
        let sunAngularRadius = 0.03;  // ~1.7 degrees
        let sunCosAngle = cos(sunAngularRadius);
        if (cosAngle >= sunCosAngle && sunDir.y > -0.05) {
            // Limb darkening effect
            let t = (1.0 - cosAngle) / (1.0 - sunCosAngle);
            let limbDarkening = sqrt(1.0 - t * t);
            let sunColor = vec3f(1.0, 0.95, 0.8) * 50.0 * limbDarkening;  // Bright white-yellow
            finalSky += sunColor;
        }

        return vec4f(finalSky, 1.0);
    }

    // Get view space Z for cascade selection
    let viewPos = uniforms.view * vec4f(worldPos, 1.0);
    let viewZ = -viewPos.z;
    let cascade = getShadowCascade(viewZ);

    // Cascade visualization
    if (lightData.visualization == 6) {
        if (cascade == 0) { return vec4f(1.0, 0.0, 0.0, 1.0); }
        return vec4f(0.0, 1.0, 0.0, 1.0);
    }

    // Shadow
    var shadow = 1.0;
    if (lightData.shadowsEnabled == 1) {
        shadow = sampleShadowPCF(worldPos, cascade);
    }

    // Apply SSAO to ambient
    var aoFactor = 1.0;
    if (lightData.ssaoEnabled == 1) {
        aoFactor = ao;
    }

    // Lighting
    var totalLight = albedo * lightData.ambient * aoFactor;

    // IBL (Image-Based Lighting) - uses pre-sampled textures from before early returns
    if (lightData.iblEnabled == 1) {
        // F0 for Fresnel (dielectric = 0.04, metallic = albedo)
        let F0 = mix(vec3f(0.04), albedo, metallic);

        // Diffuse IBL (using pre-sampled irradiance)
        let kD = (1.0 - metallic);  // Metals have no diffuse
        let diffuseIBL = kD * albedo * iblDiffuseSample * lightData.iblDiffuseIntensity;

        // Specular IBL (using pre-sampled environment, R already computed).
        // Roughness-aware split-sum approximation: rough surfaces don't get the
        // full grazing-angle Fresnel boost (which made rough stone sparkle with sky).
        let NdotV = max(dot(normal, viewDir), 0.0);
        let specularIBL = envBRDFApprox(F0, roughness, NdotV) * iblSpecularSample * lightData.iblSpecularIntensity;

        totalLight += (diffuseIBL + specularIBL) * aoFactor;
    }

    // Directional light (sun)
    let L = -normalize(uniforms.lightDir.xyz);
    let NdotL = max(dot(normal, L), 0.0);
    let sunDiffuse = albedo * NdotL * lightData.sunIntensity * shadow;

    // Sun specular
    let H = normalize(L + viewDir);
    let NdotH = max(dot(normal, H), 0.0);
    let specPower = max(2.0 / (roughness * roughness) - 2.0, 1.0);
    let sunSpecular = pow(NdotH, specPower) * (1.0 - roughness) * NdotL * lightData.sunIntensity * shadow;

    totalLight += sunDiffuse + vec3f(sunSpecular);

    // Point lights - either use standard uniform array or tiled lighting
    if (lightData.tiledLightingEnabled != 0) {
        // Tiled deferred lighting: use tile-culled light indices
        let tileX = u32(in.position.x) / TILE_SIZE;
        let tileY = u32(in.position.y) / TILE_SIZE;
        let tileIndex = tileY * tiledUniforms.tileCountX + tileX;
        let tileOffset = tileIndex * (1u + MAX_LIGHTS_PER_TILE);

        let tileLightCount = tileLightIndices[tileOffset];
        for (var i = 0u; i < tileLightCount && i < MAX_LIGHTS_PER_TILE; i++) {
            let lightIndex = tileLightIndices[tileOffset + 1u + i];
            let light = tiledLights[lightIndex];
            let lightDir = light.position.xyz - worldPos;
            let distance = length(lightDir);
            let Lp = normalize(lightDir);

            let attenuation = lightAttenuation(distance, light.position.w);
            let NdotLp = max(dot(normal, Lp), 0.0);
            let diffuse = albedo * NdotLp;

            let Hp = normalize(Lp + viewDir);
            let NdotHp = max(dot(normal, Hp), 0.0);
            let specular = pow(NdotHp, specPower) * (1.0 - roughness) * NdotLp;

            totalLight += (diffuse + vec3f(specular)) * light.color.rgb * light.color.a * attenuation;
        }
    } else {
        // Standard point lights from uniform array
        for (var i = 0; i < lightData.numLights; i++) {
            let light = lightData.lights[i];
            let lightDir = light.position.xyz - worldPos;
            let distance = length(lightDir);
            let Lp = normalize(lightDir);

            let attenuation = lightAttenuation(distance, light.position.w);
            let NdotLp = max(dot(normal, Lp), 0.0);
            let diffuse = albedo * NdotLp;

            let Hp = normalize(Lp + viewDir);
            let NdotHp = max(dot(normal, Hp), 0.0);
            let specular = pow(NdotHp, specPower) * (1.0 - roughness) * NdotLp;

            totalLight += (diffuse + vec3f(specular)) * light.color.rgb * light.color.a * attenuation;
        }
    }

    // Output linear HDR; tonemapping + sRGB encoding happen once in the final blit
    return vec4f(totalLight, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry layoutEntries[14] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[3].binding = 3;
        layoutEntries[3].visibility = WGPUShaderStage_Fragment;
        layoutEntries[3].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[4].binding = 4;
        layoutEntries[4].visibility = WGPUShaderStage_Fragment;
        layoutEntries[4].texture.sampleType = WGPUTextureSampleType_Depth;
        layoutEntries[4].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[5].binding = 5;
        layoutEntries[5].visibility = WGPUShaderStage_Fragment;
        layoutEntries[5].texture.sampleType = WGPUTextureSampleType_Depth;
        layoutEntries[5].texture.viewDimension = WGPUTextureViewDimension_2DArray;

        layoutEntries[6].binding = 6;
        layoutEntries[6].visibility = WGPUShaderStage_Fragment;
        layoutEntries[6].sampler.type = WGPUSamplerBindingType_Comparison;

        layoutEntries[7].binding = 7;
        layoutEntries[7].visibility = WGPUShaderStage_Fragment;
        layoutEntries[7].sampler.type = WGPUSamplerBindingType_NonFiltering;

        layoutEntries[8].binding = 8;
        layoutEntries[8].visibility = WGPUShaderStage_Fragment;
        layoutEntries[8].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        layoutEntries[8].texture.viewDimension = WGPUTextureViewDimension_2D;

        // IBL environment cubemap
        layoutEntries[9].binding = 9;
        layoutEntries[9].visibility = WGPUShaderStage_Fragment;
        layoutEntries[9].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[9].texture.viewDimension = WGPUTextureViewDimension_Cube;

        // IBL sampler
        layoutEntries[10].binding = 10;
        layoutEntries[10].visibility = WGPUShaderStage_Fragment;
        layoutEntries[10].sampler.type = WGPUSamplerBindingType_Filtering;

        // Tiled lighting: all lights storage buffer
        layoutEntries[11].binding = 11;
        layoutEntries[11].visibility = WGPUShaderStage_Fragment;
        layoutEntries[11].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;

        // Tiled lighting: tile light indices storage buffer
        layoutEntries[12].binding = 12;
        layoutEntries[12].visibility = WGPUShaderStage_Fragment;
        layoutEntries[12].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;

        // Tiled lighting: uniforms
        layoutEntries[13].binding = 13;
        layoutEntries[13].visibility = WGPUShaderStage_Fragment;
        layoutEntries[13].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 14;
        layoutDesc.entries = layoutEntries;
        lightingBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &lightingBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = kHdrFormat;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        lightingPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Depth-only view for G-buffer depth sampling
        WGPUTextureViewDescriptor depthOnlyViewDesc = {};
        depthOnlyViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthOnlyViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthOnlyViewDesc.mipLevelCount = 1;
        depthOnlyViewDesc.arrayLayerCount = 1;
        depthOnlyViewDesc.aspect = WGPUTextureAspect_DepthOnly;
        WGPUTextureView depthOnlyView = wgpuTextureCreateView(gBufferDepthStencil_, &depthOnlyViewDesc);

        WGPUBindGroupEntry bindEntries[14] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = uniformBuffer_;
        bindEntries[0].size = kFrameUniformSize;

        bindEntries[1].binding = 1;
        bindEntries[1].buffer = lightBuffer_;
        bindEntries[1].size = sizeof(float) * (kMaxPointLights * 8 + 16);

        bindEntries[2].binding = 2;
        bindEntries[2].textureView = gBufferNormalMetallicView_;

        bindEntries[3].binding = 3;
        bindEntries[3].textureView = gBufferAlbedoView_;

        bindEntries[4].binding = 4;
        bindEntries[4].textureView = depthOnlyView;

        bindEntries[5].binding = 5;
        bindEntries[5].textureView = shadowMapArrayView_;

        bindEntries[6].binding = 6;
        bindEntries[6].sampler = shadowSampler_;

        bindEntries[7].binding = 7;
        bindEntries[7].sampler = sampler_;

        bindEntries[8].binding = 8;
        bindEntries[8].textureView = ssaoBlurTextureView_;

        // IBL environment cubemap
        bindEntries[9].binding = 9;
        bindEntries[9].textureView = envCubemapView_;

        // IBL sampler
        bindEntries[10].binding = 10;
        bindEntries[10].sampler = envSampler_;

        // Tiled lighting: all lights storage buffer
        bindEntries[11].binding = 11;
        bindEntries[11].buffer = allLightsBuffer_;
        bindEntries[11].size = sizeof(float) * kMaxTotalLights * 8;

        // Tiled lighting: tile light indices storage buffer
        bindEntries[12].binding = 12;
        bindEntries[12].buffer = tileLightIndicesBuffer_;
        bindEntries[12].size = sizeof(uint32_t) * (1 + kMaxLightsPerTile) * numTilesX_ * numTilesY_;

        // Tiled lighting: uniforms
        bindEntries[13].binding = 13;
        bindEntries[13].buffer = tiledLightingUniformBuffer_;
        bindEntries[13].size = 16;  // TiledLightingUniforms: 4 u32s

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = lightingBindGroupLayout_;
        bindGroupDesc.entryCount = 14;
        bindGroupDesc.entries = bindEntries;
        lightingBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuTextureViewRelease(depthOnlyView);
        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct BlitUniforms {
    bloomIntensity: f32,
    ssrWeight: f32,   // 0 when the source already contains SSR (TAA output)
    exposure: f32,
    tonemap: f32,     // 0 for debug visualizations (show raw values)
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;
@group(0) @binding(2) var ssrTexture: texture_2d<f32>;
@group(0) @binding(3) var bloomTexture: texture_2d<f32>;
@group(0) @binding(4) var<uniform> uniforms: BlitUniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let baseColor = textureSample(blitTexture, blitSampler, uv);
    let ssr = textureSample(ssrTexture, blitSampler, uv);
    let bloom = textureSample(bloomTexture, blitSampler, uv);

    // Blend SSR based on alpha (reflectivity)
    var finalColor = mix(baseColor.rgb, ssr.rgb, ssr.a * uniforms.ssrWeight);

    // Add bloom (HDR)
    finalColor += bloom.rgb * uniforms.bloomIntensity;

    if (uniforms.tonemap > 0.5) {
        finalColor = acesFilm(finalColor * uniforms.exposure);
    }

    // The surface is a linear (non-sRGB) format, so encode here
    return vec4f(linearToSrgb(clamp(finalColor, vec3f(0.0), vec3f(1.0))), 1.0);
}

// Narkowicz ACES filmic approximation
fn acesFilm(x: vec3f) -> vec3f {
    let a = 2.51;
    let b = 0.03;
    let c = 2.43;
    let d = 0.59;
    let e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), vec3f(0.0), vec3f(1.0));
}

fn linearToSrgb(c: vec3f) -> vec3f {
    let lo = c * 12.92;
    let hi = 1.055 * pow(c, vec3f(1.0 / 2.4)) - 0.055;
    return select(hi, lo, c <= vec3f(0.0031308));
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry layoutEntries[5] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[3].binding = 3;
        layoutEntries[3].visibility = WGPUShaderStage_Fragment;
        layoutEntries[3].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[4].binding = 4;
        layoutEntries[4].visibility = WGPUShaderStage_Fragment;
        layoutEntries[4].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 5;
        layoutDesc.entries = layoutEntries;
        blitBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &blitBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        WGPUSamplerDescriptor blitSamplerDesc = {};
        blitSamplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        blitSamplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        blitSamplerDesc.magFilter = WGPUFilterMode_Linear;
        blitSamplerDesc.minFilter = WGPUFilterMode_Linear;
        blitSamplerDesc.maxAnisotropy = 1;
        blitSampler_ = wgpuDeviceCreateSampler(device, &blitSamplerDesc);

        // Create blit uniform buffer (32 bytes for WGSL alignment: f32 + vec3f with 16-byte alignment)
        WGPUBufferDescriptor bufDesc = {};
        bufDesc.size = 32;
        bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        blitUniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);

        // Create dummy black texture for bloom placeholder
        WGPUTextureDescriptor dummyDesc = {};
        dummyDesc.size = {1, 1, 1};
        dummyDesc.format = WGPUTextureFormat_RGBA16Float;
        dummyDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        dummyDesc.dimension = WGPUTextureDimension_2D;
        dummyDesc.mipLevelCount = 1;
        dummyDesc.sampleCount = 1;
        WGPUTexture dummyBloomTex = wgpuDeviceCreateTexture(device, &dummyDesc);
        WGPUTextureView dummyBloomView = wgpuTextureCreateView(dummyBloomTex, nullptr);

        WGPUBindGroupEntry bindEntries[5] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].textureView = outputTextureView_;

        bindEntries[1].binding = 1;
        bindEntries[1].sampler = blitSampler_;

        bindEntries[2].binding = 2;
        bindEntries[2].textureView = ssrTextureView_;

        bindEntries[3].binding = 3;
        bindEntries[3].textureView = dummyBloomView;  // Placeholder until bloom resources created

        bindEntries[4].binding = 4;
        bindEntries[4].buffer = blitUniformBuffer_;
        bindEntries[4].size = 32;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = blitBindGroupLayout_;
        bindGroupDesc.entryCount = 5;
        bindGroupDesc.entries = bindEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuTextureViewRelease(dummyBloomView);
        wgpuTextureRelease(dummyBloomTex);
        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createLightOrbPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderCode = R"(
            struct Uniforms {
                mvp: mat4x4f,
                view: mat4x4f,
                invProj: mat4x4f,
                invView: mat4x4f,
                camPos: vec4f,
                lightDir: vec4f,
            };
            @group(0) @binding(0) var<uniform> uniforms: Uniforms;

            struct LightData {
                position: vec4f,
                color: vec4f,
            };
            struct Lights {
                lights: array<LightData, 16>,
                numLights: i32,
            };
            @group(0) @binding(1) var<uniform> lightData: Lights;

            struct VertexOutput {
                @builtin(position) position: vec4f,
                @location(0) color: vec3f,
                @location(1) uv: vec2f,
            };

            @vertex
            fn vs_main(@builtin(vertex_index) vertexIndex: u32, @builtin(instance_index) instanceIndex: u32) -> VertexOutput {
                // Billboard quad vertices
                var quadPositions = array<vec2f, 6>(
                    vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
                    vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
                );

                let lightPos = lightData.lights[instanceIndex].position.xyz;
                let lightColor = lightData.lights[instanceIndex].color;
                // Orb size from the light's range (scale independent), with a minimum
                // on-screen size so distant fireflies stay visible
                let camPos = uniforms.camPos.xyz;
                let dist = length(lightPos - camPos);
                let size = max(lightData.lights[instanceIndex].position.w * 0.03, dist * 0.004);

                // Billboard: use camera right/up vectors
                let right = vec3f(uniforms.view[0][0], uniforms.view[1][0], uniforms.view[2][0]);
                let up = vec3f(uniforms.view[0][1], uniforms.view[1][1], uniforms.view[2][1]);

                let offset = quadPositions[vertexIndex];
                let worldPos = lightPos + right * offset.x * size + up * offset.y * size;

                var output: VertexOutput;
                output.position = uniforms.mvp * vec4f(worldPos, 1.0);
                // Pass color without intensity multiplication - handle in fragment
                output.color = lightColor.rgb;
                output.uv = offset * 0.5 + 0.5;
                return output;
            }

            @fragment
            fn fs_main(input: VertexOutput) -> @location(0) vec4f {
                // Distance from center (0-0.5 range, 0 = center)
                let dist = length(input.uv - vec2f(0.5));

                // Bright core with soft colored glow
                // Core: small bright center
                let core = exp(-dist * dist * 80.0);  // Sharp bright center
                // Glow: soft outer halo
                let glow = exp(-dist * dist * 24.0);  // Soft falloff (fades out before the quad edge)

                // Combine: white-ish core + colored glow
                let coreColor = vec3f(1.0, 0.95, 0.9);  // Warm white core
                let glowColor = input.color;            // Firefly color for glow

                let finalColor = coreColor * core * 0.8 + glowColor * glow * 0.6;
                let alpha = max(core, glow * 0.5);

                // Soft edge fade
                let edgeFade = 1.0 - smoothstep(0.4, 0.5, dist);

                return vec4f(finalColor * edgeFade, alpha * edgeFade);
            }
        )";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout - reuse uniform and light buffers
        WGPUBindGroupLayoutEntry layoutEntries[2] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Vertex;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Vertex;
        layoutEntries[1].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 2;
        layoutDesc.entries = layoutEntries;
        lightOrbBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &lightOrbBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Blend state for additive blending
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_One;
        blendState.color.dstFactor = WGPUBlendFactor_One;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_One;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = kHdrFormat;  // Match outputTexture_ format
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.fragment = &fragmentState;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        // Depth-test against the G-buffer so orbs are hidden behind geometry
        WGPUDepthStencilState orbDepth = {};
        orbDepth.format = WGPUTextureFormat_Depth24PlusStencil8;
        orbDepth.depthWriteEnabled = WGPUOptionalBool_False;
        orbDepth.depthCompare = WGPUCompareFunction_Less;
        orbDepth.stencilFront.compare = WGPUCompareFunction_Always;
        orbDepth.stencilBack.compare = WGPUCompareFunction_Always;
        orbDepth.stencilReadMask = 0;
        orbDepth.stencilWriteMask = 0;
        pipelineDesc.depthStencil = &orbDepth;

        lightOrbPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Create bind group
        WGPUBindGroupEntry bindEntries[2] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = uniformBuffer_;
        bindEntries[0].size = kFrameUniformSize;

        bindEntries[1].binding = 1;
        bindEntries[1].buffer = lightBuffer_;
        bindEntries[1].size = sizeof(float) * (kMaxPointLights * 8 + 16);

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = lightOrbBindGroupLayout_;
        bindGroupDesc.entryCount = 2;
        bindGroupDesc.entries = bindEntries;
        lightOrbBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void releaseLightOrbResources() {
        if (lightOrbPipeline_) { wgpuRenderPipelineRelease(lightOrbPipeline_); lightOrbPipeline_ = nullptr; }
        if (lightOrbBindGroup_) { wgpuBindGroupRelease(lightOrbBindGroup_); lightOrbBindGroup_ = nullptr; }
        if (lightOrbBindGroupLayout_) { wgpuBindGroupLayoutRelease(lightOrbBindGroupLayout_); lightOrbBindGroupLayout_ = nullptr; }
    }

    void renderLightOrbs() {
        if (!showLightOrbs_ || numPointLights_ <= 0) return;

        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = outputTextureView_;
        colorAttachment.loadOp = WGPULoadOp_Load;  // Don't clear, add to existing
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = gBufferDepthStencilView_;
        depthAttachment.depthReadOnly = true;
        depthAttachment.stencilReadOnly = true;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;
        passDesc.depthStencilAttachment = &depthAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, lightOrbPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, lightOrbBindGroup_, 0, nullptr);
        // 6 vertices per quad, one instance per light
        wgpuRenderPassEncoderDraw(pass, 6, static_cast<uint32_t>(numPointLights_), 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void renderGBufferPass() {
        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachments[3] = {};
        colorAttachments[0].view = gBufferNormalMetallicView_;
        colorAttachments[0].loadOp = WGPULoadOp_Clear;
        colorAttachments[0].storeOp = WGPUStoreOp_Store;
        colorAttachments[0].clearValue = {0, 0, 0, 1};
        colorAttachments[0].depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        colorAttachments[1].view = gBufferAlbedoView_;
        colorAttachments[1].loadOp = WGPULoadOp_Clear;
        colorAttachments[1].storeOp = WGPUStoreOp_Store;
        colorAttachments[1].clearValue = {0, 0, 0, 1};
        colorAttachments[1].depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        colorAttachments[2].view = velocityTextureView_;
        colorAttachments[2].loadOp = WGPULoadOp_Clear;
        colorAttachments[2].storeOp = WGPUStoreOp_Store;
        colorAttachments[2].clearValue = {0, 0, 0, 0};  // Zero velocity for background
        colorAttachments[2].depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = gBufferDepthStencilView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;
        depthAttachment.stencilLoadOp = WGPULoadOp_Clear;
        depthAttachment.stencilStoreOp = WGPUStoreOp_Store;
        depthAttachment.stencilClearValue = 0;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 3;
        passDesc.colorAttachments = colorAttachments;
        passDesc.depthStencilAttachment = &depthAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, gBufferBindGroup_, 0, nullptr);  // Per-frame uniforms
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, totalVertices_ * kVertexStride);

        if (useIndexBuffer_ && indexBuffer_) {
            wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint32, 0, indexCount_ * sizeof(uint32_t));

            // Draw each primitive with its material bind group
            // Note: baseVertex is already baked into indices, so pass 0
            WGPURenderPipeline lastPipeline = nullptr;
            for (const auto& prim : primitives_) {
                // Select pipeline based on double-sided flag
                WGPURenderPipeline pipeline = prim.doubleSided ? gBufferPipelineDoubleSided_ : gBufferPipeline_;
                if (pipeline != lastPipeline) {
                    wgpuRenderPassEncoderSetPipeline(pass, pipeline);
                    lastPipeline = pipeline;
                }
                wgpuRenderPassEncoderSetBindGroup(pass, 1, prim.materialBindGroup, 0, nullptr);
                wgpuRenderPassEncoderDrawIndexed(pass, prim.indexCount, 1, prim.firstIndex, 0, 0);
            }
        } else {
            // Non-indexed draw (built-in geometry uses first primitive's material)
            wgpuRenderPassEncoderSetPipeline(pass, gBufferPipeline_);
            if (!primitives_.empty()) {
                wgpuRenderPassEncoderSetBindGroup(pass, 1, primitives_[0].materialBindGroup, 0, nullptr);
            }
            wgpuRenderPassEncoderDraw(pass, static_cast<uint32_t>(totalVertices_), 1, 0, 0);
        }
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void renderLightingPass() {
        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = outputTextureView_;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.1f, 0.1f, 0.15f, 1.0f};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, lightingPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, lightingBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }
};
