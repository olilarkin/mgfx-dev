#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace mgfx::onnx {

/// Execution provider preference
enum class Provider {
    CPU,    ///< CPU execution (always available)
    WebGPU, ///< WebGPU via Dawn (requires ORT built with WebGPU EP)
    Auto    ///< Try WebGPU first, fall back to CPU
};

/// Options for creating an inference session
struct SessionOptions {
    Provider provider = Provider::Auto;
};

/// ONNX Runtime inference session
class Session {
public:
    ~Session();
    Session(Session&&) noexcept;
    Session& operator=(Session&&) noexcept;

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /// Load model from file path
    static std::unique_ptr<Session> Create(const std::string& modelPath,
                                           const SessionOptions& opts = {});

    /// Load model from memory buffer
    static std::unique_ptr<Session> Create(const void* data, size_t size,
                                           const SessionOptions& opts = {});

    /// Run inference with float input, returns float output
    /// @param inputData Input tensor data (flattened)
    /// @param inputShape Shape of the input tensor (e.g., {1, 1, 28, 28})
    /// @return Output tensor data (flattened)
    std::vector<float> run(std::span<const float> inputData,
                           const std::vector<int64_t>& inputShape);

    /// Get the active execution provider name
    std::string providerName() const;

private:
    Session();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Check if WebGPU EP is available in this ORT build
bool isWebGPUAvailable();

/// Get ONNX Runtime version string
std::string version();

} // namespace mgfx::onnx
