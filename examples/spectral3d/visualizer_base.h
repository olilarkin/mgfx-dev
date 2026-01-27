#pragma once

#include "spectral_history.h"
#include <webgpu/webgpu.h>
#include <glm/glm.hpp>
#include <string>

// Base class for 3D spectral visualizers
// Each visualizer renders FFT data as a 3D representation
class VisualizerBase {
public:
    virtual ~VisualizerBase() = default;

    // Initialize GPU resources
    virtual void initialize(WGPUDevice device, WGPUQueue queue,
                           WGPUTextureFormat colorFormat,
                           WGPUTextureFormat depthFormat,
                           int sampleCount) = 0;

    // Update visualizer state from spectral history
    // Called every frame before render
    template <size_t NumBins, size_t HistorySize>
    void update(const SpectralHistory<NumBins, HistorySize>& history, float deltaTime) {
        updateImpl(history.getFrame(0), NumBins, HistorySize, deltaTime);
    }

    // Render the visualizer
    virtual void render(WGPURenderPassEncoder encoder,
                       const glm::mat4& viewProj,
                       const glm::vec3& cameraPos) = 0;

    // ImGui controls for this visualizer
    virtual void onImGui() {}

    // Visualizer name for UI
    virtual const char* name() const = 0;

    // Visibility
    bool isVisible() const { return visible_; }
    void setVisible(bool visible) { visible_ = visible; }

    // Position in 3D scene
    const glm::vec3& position() const { return position_; }
    void setPosition(const glm::vec3& pos) { position_ = pos; }

    // Scale
    const glm::vec3& scale() const { return scale_; }
    void setScale(const glm::vec3& s) { scale_ = s; }

protected:
    // Implementation of update that receives raw data
    virtual void updateImpl(const float* currentFrame, size_t numBins,
                           size_t historySize, float deltaTime) = 0;

    bool visible_ = true;
    glm::vec3 position_{0.0f};
    glm::vec3 scale_{1.0f};
};
