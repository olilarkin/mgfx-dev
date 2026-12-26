#include "gaussian_splat_demo.h"

#include "include/core/SkData.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>

namespace {

// A trefoil assembled from fine, twisting strands of anisotropic Gaussians.
glm::vec3 curve(float t) {
    return {std::sin(t) + 2 * std::sin(2 * t), std::cos(t) - 2 * std::cos(2 * t),
            -std::sin(3 * t)};
}

std::vector<mgfx::GaussianSplat> knot() {
    std::vector<mgfx::GaussianSplat> model;
    constexpr int strands = 112, samples = 480;
    model.reserve(strands * samples);
    for (int i = 0; i < samples; ++i) {
        float t = glm::two_pi<float>() * i / samples;
        auto tangent = glm::normalize(curve(t + .001f) - curve(t - .001f));
        auto normal = glm::normalize(glm::cross(tangent, glm::vec3(0, 0, 1)));
        auto binormal = glm::cross(tangent, normal);
        auto q = glm::quat_cast(glm::mat3(tangent, normal, binormal));
        for (int j = 0; j < strands; ++j) {
            float a = glm::two_pi<float>() * j / strands;
            float twist = a + 3 * t;
            auto radial = normal * std::cos(twist) + binormal * std::sin(twist);
            float ridge = .5f + .5f * std::cos(8 * a);
            float radius = .32f + .09f * ridge + .04f * std::sin(3 * t + a);
            auto p = curve(t) + radius * radial;
            float light = .55f + .45f * glm::dot(radial, glm::vec3(-.4f, .7f, .55f));
            float blend = .5f + .5f * std::sin(a + 2 * t);
            auto rgb = glm::mix(glm::vec3(.08f, .48f, .95f), glm::vec3(.27f, 1.f, .84f), blend);
            if (j % 14 < 3) rgb = glm::vec3(1.f, .52f + .4f * ridge, .32f);
            rgb *= (.34f + .66f * light) * (.5f + .5f * ridge);
            model.push_back({{p.x, p.y, p.z}, {.061f, .014f, .014f}, {q.w, q.x, q.y, q.z},
                             {rgb.r, rgb.g, rgb.b, .78f}});
        }
    }
    return model;
}

} // namespace

std::vector<mgfx::GaussianSplat> GaussianSplatDemo::load(const std::string& path,
                                                         std::string& error) {
    if (path.empty()) return knot();
    if (!path.ends_with(".splat") && !path.ends_with(".ply")) {
        error = "Expected .splat or .ply";
        return {};
    }
    mgfx::ResourceManager resources;
    auto data = resources.loadData(path);
    if (!data) {
        error = "Cannot read " + path;
        return {};
    }
    auto format = path.ends_with(".ply") ? mgfx::GaussianSplatFormat::Ply
                                         : mgfx::GaussianSplatFormat::Splat;
    return mgfx::decodeGaussianSplats({data->bytes(), data->size()}, format, error);
}

bool GaussianSplatDemo::init(mgfx::Window& window, const std::string& path, float yaw, float pitch,
                             float zoom, mgfx::GaussianSplatSort mode) {
    window_ = &window;
    std::string error;
    auto model = load(path, error);
    if (!model.empty()) {
        renderer_ = mgfx::GaussianSplatRenderer::Create(window.device(), window.surfaceFormat(),
                                                        model, error, mode);
    }
    if (!renderer_) {
        std::cerr << "Gaussian splats: " << error << '\n';
        return false;
    }
    std::cout << "Loaded " << model.size() << " Gaussian splats, "
              << (renderer_->sortMode() == mgfx::GaussianSplatSort::GPU ? "GPU" : "CPU")
              << " depth sort\n";

    frameModel(model);
    yaw_ = glm::radians(yaw);
    pitch_ = glm::radians(pitch);
    zoom_ = std::clamp(zoom, .02f, 100.f);
    return true;
}

void GaussianSplatDemo::frameModel(std::span<const mgfx::GaussianSplat> model) {
    // Frame the central 98% of each coordinate so stray floaters in a scan
    // don't shrink the subject to a dot. Keep single splats visible too.
    std::vector<float> values(model.size());
    size_t trim = values.size() / 100;
    glm::vec3 halfSize;
    for (int axis = 0; axis < 3; ++axis) {
        for (size_t i = 0; i < model.size(); ++i) values[i] = model[i].center[axis];
        std::nth_element(values.begin(), values.begin() + trim, values.end());
        float low = values[trim];
        auto high = values.end() - 1 - trim;
        std::nth_element(values.begin(), high, values.end());
        halfSize[axis] = (*high - low) * .5f;
        center_[axis] = low + halfSize[axis];
    }
    radius_ = std::max({halfSize.x, halfSize.y, halfSize.z});
    if (radius_ == 0) {
        const auto& scale = model.front().scale;
        radius_ = std::max(.0001f, 3 * *std::max_element(scale.begin(), scale.end()));
    }
}

glm::mat4 GaussianSplatDemo::matrix(float aspect, float yaw) const {
    float distance = 3.2f * radius_ / (zoom_ * std::min(aspect, 1.f));
    auto projection = glm::perspectiveRH_ZO(glm::radians(45.f), aspect, .001f * radius_,
                                             distance + 100.f * radius_);
    auto view = glm::translate(glm::mat4(1), glm::vec3(0, 0, -distance));
    view = glm::rotate(view, pitch_, glm::vec3(1, 0, 0));
    view = glm::rotate(view, yaw, glm::vec3(0, 1, 0));
    return projection * glm::translate(view, -center_);
}

void GaussianSplatDemo::render(WGPURenderPassEncoder pass) {
    float w = window_->pixelWidth(), h = window_->pixelHeight();
    if (w <= 0 || h <= 0) return;
    float aspect = w / h;
    auto m = matrix(aspect, yaw_);
    renderer_->draw(pass, std::span<const float, 16>(glm::value_ptr(m), 16), w, h);
}

void GaussianSplatDemo::event(const mgfx::Event& event) {
    using Type = mgfx::Event::Type;
    if (event.type == Type::MouseMotion &&
        (event.motion.state & mgfx::MouseButton::Left) != mgfx::MouseButton::None) {
        yaw_ += .008f * event.motion.xrel;
        pitch_ += .008f * event.motion.yrel;
    } else if (event.type == Type::MouseWheel) {
        zoom_ = std::clamp(zoom_ * std::exp(.1f * event.wheel.y), .02f, 100.f);
    } else if (event.type == Type::KeyDown && event.key.keycode == 'r') {
        yaw_ = pitch_ = 0;
        zoom_ = 1;
    }
}
