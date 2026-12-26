#pragma once

#include <mgfx/mgfx.h>
#include <glm/glm.hpp>

class GaussianSplatDemo {
public:
    bool init(mgfx::Window& window, const std::string& path, float yaw, float pitch,
              float zoom, mgfx::GaussianSplatSort mode);
#ifndef __EMSCRIPTEN__
    bool benchmark(mgfx::Window& window, const std::string& path, int count, int frames);
#endif
    void render(WGPURenderPassEncoder pass);
    void event(const mgfx::Event& event);

private:
    static std::vector<mgfx::GaussianSplat> load(const std::string& path, std::string& error);
    void frameModel(std::span<const mgfx::GaussianSplat> model);
    glm::mat4 matrix(float aspect, float yaw) const;

    mgfx::Window* window_ = nullptr;
    std::unique_ptr<mgfx::GaussianSplatRenderer> renderer_;
    glm::vec3 center_{};
    float radius_ = 1;
    float yaw_ = 0, pitch_ = 0, zoom_ = 1;
};
