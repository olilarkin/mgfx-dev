#include "mgfx_onnx.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <unordered_map>

#include <onnxruntime_cxx_api.h>

// For passing Dawn proc table to WebGPU EP
#if __has_include(<dawn/native/DawnNative.h>)
#include <dawn/native/DawnNative.h>
#define MGFX_HAS_DAWN_NATIVE 1
#endif

namespace mgfx::onnx {

// Shared ORT environment (one per process)
static Ort::Env& getEnv()
{
    static Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "mgfx"};
    return env;
}

struct Session::Impl {
    Ort::Session session{nullptr};
    std::vector<std::string> inputNames;
    std::vector<std::string> outputNames;
    std::string activeProvider;
};

Session::Session() : impl_(std::make_unique<Impl>()) {}
Session::~Session() = default;
Session::Session(Session&&) noexcept = default;
Session& Session::operator=(Session&&) noexcept = default;

struct SessionSetup {
    Ort::SessionOptions options;
    std::string provider;
};

static SessionSetup createSessionOptions(const SessionOptions& opts)
{
    // Ensure Env exists before EP initialization (WebGPU EP uses the logger)
    getEnv();

    Ort::SessionOptions sessionOpts;

    if (opts.provider == Provider::WebGPU || opts.provider == Provider::Auto) {
        try {
            std::unordered_map<std::string, std::string> providerOpts;

#if MGFX_HAS_DAWN_NATIVE
            // Pass the Dawn proc table so ORT uses the same Dawn instance as MGFX.
            // This requires ORT to be built against the same Dawn revision as Skia
            // (see scripts/build-ort-webgpu.sh which pins to Skia m144's Dawn).
            providerOpts["dawnProcTable"] = std::to_string(
                reinterpret_cast<size_t>(&dawn::native::GetProcs()));
#endif

            sessionOpts.AppendExecutionProvider("WebGPU", providerOpts);
            std::cout << "[mgfx::onnx] WebGPU execution provider enabled" << std::endl;
            return {std::move(sessionOpts), "WebGpuExecutionProvider"};
        }
        catch (const Ort::Exception& e) {
            if (opts.provider == Provider::WebGPU) {
                throw std::runtime_error(
                    std::string("WebGPU EP requested but not available: ") + e.what());
            }
            // Auto mode: fall back to CPU
            std::cout << "[mgfx::onnx] WebGPU EP not available, falling back to CPU" << std::endl;
        }
    }

    // CPU is always available (default)
    return {std::move(sessionOpts), "CPUExecutionProvider"};
}

std::unique_ptr<Session> Session::Create(const std::string& modelPath,
                                         const SessionOptions& opts)
{
    auto session = std::unique_ptr<Session>(new Session());

    auto setup = createSessionOptions(opts);
    session->impl_->session = Ort::Session(getEnv(), modelPath.c_str(), setup.options);
    session->impl_->activeProvider = std::move(setup.provider);

    // Cache input/output names
    session->impl_->inputNames = session->impl_->session.GetInputNames();
    session->impl_->outputNames = session->impl_->session.GetOutputNames();

    return session;
}

std::unique_ptr<Session> Session::Create(const void* data, size_t size,
                                         const SessionOptions& opts)
{
    auto session = std::unique_ptr<Session>(new Session());

    auto setup = createSessionOptions(opts);
    session->impl_->session = Ort::Session(getEnv(), data, size, setup.options);
    session->impl_->activeProvider = std::move(setup.provider);

    // Cache input/output names
    session->impl_->inputNames = session->impl_->session.GetInputNames();
    session->impl_->outputNames = session->impl_->session.GetOutputNames();

    return session;
}

std::vector<float> Session::run(std::span<const float> inputData,
                                const std::vector<int64_t>& inputShape)
{
    auto& s = impl_->session;

    // Create input tensor
    auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    auto inputTensor = Ort::Value::CreateTensor<float>(
        memoryInfo,
        const_cast<float*>(inputData.data()),
        inputData.size(),
        inputShape.data(),
        inputShape.size());

    // Prepare name pointers
    std::vector<const char*> inputNamePtrs;
    inputNamePtrs.reserve(impl_->inputNames.size());
    for (const auto& name : impl_->inputNames) {
        inputNamePtrs.push_back(name.c_str());
    }

    std::vector<const char*> outputNamePtrs;
    outputNamePtrs.reserve(impl_->outputNames.size());
    for (const auto& name : impl_->outputNames) {
        outputNamePtrs.push_back(name.c_str());
    }

    // Run inference
    auto outputTensors = s.Run(
        Ort::RunOptions{nullptr},
        inputNamePtrs.data(),
        &inputTensor,
        1,
        outputNamePtrs.data(),
        outputNamePtrs.size());

    // Extract output data
    if (outputTensors.empty()) {
        return {};
    }

    auto& output = outputTensors[0];
    auto typeInfo = output.GetTensorTypeAndShapeInfo();
    size_t numElements = typeInfo.GetElementCount();

    const float* outputData = output.GetTensorData<float>();
    return {outputData, outputData + numElements};
}

std::string Session::providerName() const
{
    return impl_->activeProvider;
}

bool isWebGPUAvailable()
{
    // Check the provider list. Note: calling AppendExecutionProvider("WebGPU", ...)
    // as a test can corrupt internal ORT state (logger), so we only check the list.
    auto providers = Ort::GetAvailableProviders();
    return std::find(providers.begin(), providers.end(),
                     "WebGpuExecutionProvider") != providers.end();
}

std::string version()
{
    return Ort::GetVersionString();
}

} // namespace mgfx::onnx
