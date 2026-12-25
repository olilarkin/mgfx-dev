#pragma once

#include <mgfx/mgfx.h>
#include <glm/glm.hpp>

class GaussianSplatDemo {
public:
    bool init(mgfx::Window& window, const std::string& path, float yaw, float pitch, float zoom);
    void render(WGPURenderPassEncoder pass);
    void event(const mgfx::Event& event);

private:
    mgfx::Window* window_ = nullptr;
    std::unique_ptr<mgfx::GaussianSplatRenderer> renderer_;
    glm::vec3 center_{};
    float radius_ = 1;
    float yaw_ = 0, pitch_ = 0, zoom_ = 1;
};
