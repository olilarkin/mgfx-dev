#include "gaussian_splat_demo.h"

#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>

namespace {

using Clock = std::chrono::steady_clock;
using Cloud = mgfx::GaussianSplatRenderer;
using Mode = mgfx::GaussianSplatSort;
using Direction = std::array<float, 3>;

std::vector<mgfx::GaussianSplat> generate(int count) {
    // Quantized coordinates deliberately create depth ties across workgroups.
    std::mt19937 rng(43);
    std::vector<mgfx::GaussianSplat> model(count);
    for (auto& s : model) {
        for (auto& v : s.center) v = float(rng() % 4096) / 2048.f - 1.f;
        s.scale = {.006f, .003f, .002f};
        s.color = {.5f, .75f, 1, .6f};
    }
    return model;
}

bool wait(mgfx::Window& window, WGPUFuture future) {
    WGPUFutureWaitInfo info{};
    info.future = future;
    return wgpuInstanceWaitAny(window.instance(), 1, &info, UINT64_MAX) == WGPUWaitStatus_Success
           && info.completed;
}

bool finish(mgfx::Window& window) {
    bool done = false;
    WGPUQueueWorkDoneCallbackInfo cb{};
    cb.mode = WGPUCallbackMode_WaitAnyOnly;
    cb.userdata1 = &done;
    cb.callback = [](WGPUQueueWorkDoneStatus status, WGPUStringView, void* data, void*) {
        *static_cast<bool*>(data) = status == WGPUQueueWorkDoneStatus_Success;
    };
    return wait(window, wgpuQueueOnSubmittedWorkDone(window.queue(), cb)) && done;
}

void submit(mgfx::Window& window, WGPUCommandEncoder encoder) {
    auto commands = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);
    wgpuQueueSubmit(window.queue(), 1, &commands);
    wgpuCommandBufferRelease(commands);
}

// Compare every index, including ties and the tail of the last workgroup.
// Axis-aligned views avoid differences from floating-point contraction in dot().
bool verify(mgfx::Window& window, std::span<const mgfx::GaussianSplat> model,
            Cloud& cpu, Cloud& gpu) {
    const auto bytes = model.size() * sizeof(uint32_t);
    WGPUBufferDescriptor desc{};
    desc.size = bytes * 2;
    desc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
    auto read = wgpuDeviceCreateBuffer(window.device(), &desc);
    bool ok = true;
    for (Direction dir : {Direction{0, 0, 1}, Direction{0, 0, -1}, Direction{1, 0, 0},
                          Direction{0, 0, 0}}) {
        auto a = cpu.sort(dir);
        auto b = gpu.sort(dir);
        if (!a || !b) {
            ok = false;
            break;
        }
        auto encoder = wgpuDeviceCreateCommandEncoder(window.device(), nullptr);
        wgpuCommandEncoderCopyBufferToBuffer(encoder, a, 0, read, 0, bytes);
        wgpuCommandEncoderCopyBufferToBuffer(encoder, b, 0, read, bytes, bytes);
        submit(window, encoder);
        bool mapped = false;
        WGPUBufferMapCallbackInfo cb{};
        cb.mode = WGPUCallbackMode_WaitAnyOnly;
        cb.userdata1 = &mapped;
        cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* data, void*) {
            *static_cast<bool*>(data) = status == WGPUMapAsyncStatus_Success;
        };
        if (!wait(window, wgpuBufferMapAsync(read, WGPUMapMode_Read, 0, desc.size, cb)) || !mapped) {
            ok = false;
            break;
        }
        auto* order = static_cast<const uint32_t*>(wgpuBufferGetConstMappedRange(read, 0, desc.size));
        float previous = 0;
        for (size_t i = 0; i < model.size(); ++i) {
            auto index = order[i];
            if (index >= model.size() || index != order[i + model.size()]) {
                std::cerr << "Index mismatch for (" << dir[0] << ", " << dir[1] << ", "
                          << dir[2] << ") at " << i << ": " << index << " vs "
                          << order[i + model.size()] << '\n';
                ok = false;
                break;
            }
            const auto& c = model[index].center;
            const float depth = c[0] * dir[0] + c[2] * dir[2];
            if (i && (depth > previous || (depth == previous && index <= order[i - 1]))) {
                std::cerr << "Incorrect depth order or unstable tie at " << i << '\n';
                ok = false;
                break;
            }
            previous = depth;
        }
        wgpuBufferUnmap(read);
        if (!ok) break;
    }
    wgpuBufferRelease(read);
    return ok;
}

bool draw(mgfx::Window& window, Cloud& cloud, WGPUTextureView target, const glm::mat4& m,
          int width, int height) {
    auto encoder = wgpuDeviceCreateCommandEncoder(window.device(), nullptr);
    WGPURenderPassColorAttachment attachment{};
    attachment.view = target;
    attachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    attachment.loadOp = WGPULoadOp_Clear;
    attachment.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor desc{};
    desc.colorAttachmentCount = 1;
    desc.colorAttachments = &attachment;
    auto pass = wgpuCommandEncoderBeginRenderPass(encoder, &desc);
    bool ok = cloud.draw(pass, std::span<const float, 16>(glm::value_ptr(m), 16), width, height);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    submit(window, encoder);
    return ok;
}

} // namespace

bool GaussianSplatDemo::benchmark(mgfx::Window& window, const std::string& path, int count,
                                  int frames) {
    WGPULimits limits{};
    if (wgpuDeviceGetLimits(window.device(), &limits) != WGPUStatus_Success ||
        uint64_t(count) * 48 > limits.maxStorageBufferBindingSize) {
        std::cerr << "Synthetic cloud exceeds device storage limit\n";
        return false;
    }
    std::string error;
    auto model = count ? generate(count) : load(path, error);
    if (model.empty()) {
        std::cerr << error << '\n';
        return false;
    }
    frameModel(model);
    pitch_ = glm::radians(28.f);
    auto create = [&](Mode mode) {
        auto cloud = Cloud::Create(window.device(), window.surfaceFormat(), model, error, mode);
        if (!cloud) std::cerr << error << '\n';
        return cloud;
    };
    auto cpu = create(Mode::CPU);
    auto gpu = create(Mode::GPU);
    if (!cpu || !gpu || !verify(window, model, *cpu, *gpu)) return false;

    const int width = window.pixelWidth(), height = window.pixelHeight();
    WGPUTextureDescriptor desc{};
    desc.dimension = WGPUTextureDimension_2D;
    desc.format = window.surfaceFormat();
    desc.size = {uint32_t(width), uint32_t(height), 1};
    desc.mipLevelCount = desc.sampleCount = 1;
    desc.usage = WGPUTextureUsage_RenderAttachment;
    auto texture = wgpuDeviceCreateTexture(window.device(), &desc);
    auto view = wgpuTextureCreateView(texture, nullptr);

    // Time throughput over a whole orbit. Drain the queue at each boundary,
    // never between frames. Camera computation and readback are outside timing.
    if (!frames) frames = 48;
    std::vector<glm::mat4> orbit;
    for (int i = 0; i < frames; ++i) {
        orbit.push_back(matrix(float(width) / height, glm::radians(360.f * i / frames)));
    }
    auto measure = [&](Cloud& cloud, bool render, int n) {
        const auto start = Clock::now();
        for (int i = 0; i < n; ++i) {
            const auto& m = orbit[i];
            if (render) {
                if (!draw(window, cloud, view, m, width, height)) return -1.0;
            } else {
                if (!cloud.sort({m[0][2], m[1][2], m[2][2]})) return -1.0;
                // Flush the CPU path's queue write just as a draw submission would.
                if (cloud.sortMode() == Mode::CPU) wgpuQueueSubmit(window.queue(), 0, nullptr);
            }
        }
        if (!finish(window)) return -1.0;
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count() / n;
    };

    std::cout << model.size() << " splats, " << width << "x" << height
              << ", exact order verified, 5 x " << frames << " moving views\n";
    bool ok = true;
    for (bool render : {false, true}) {
        double times[2][5]{};
        Cloud* clouds[] = {cpu.get(), gpu.get()};
        for (auto* cloud : clouds) {
            if (measure(*cloud, render, std::min(frames, 6)) <= 0) ok = false;
        }
        for (int run = 0; run < 5 && ok; ++run) {
            for (int j = 0; j < 2; ++j) {
                int backend = (run + j) % 2;
                auto ms = measure(*clouds[backend], render, frames);
                if (ms <= 0) ok = false;
                times[backend][run] = ms;
            }
        }
        if (!ok) break;
        std::cout << std::fixed << std::setprecision(4);
        for (int i = 0; i < 2; ++i) {
            std::cout << (render ? "sort+draw" : "sort") << (i ? " gpu" : " cpu") << " ms/frame";
            for (double t : times[i]) std::cout << " " << t;
            std::cout << '\n';
            std::sort(std::begin(times[i]), std::end(times[i]));
        }
        std::cout << (render ? "sort+draw" : "sort")
                  << " median ms/frame: cpu=" << times[0][2] << " gpu=" << times[1][2]
                  << " speedup=" << times[0][2] / times[1][2] << "x\n";
    }
    wgpuTextureViewRelease(view);
    wgpuTextureRelease(texture);
    return ok;
}
