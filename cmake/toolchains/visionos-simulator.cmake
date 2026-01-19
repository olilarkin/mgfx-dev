# visionOS Simulator Toolchain for MGFX
# Usage: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/visionos-simulator.cmake ...

set(CMAKE_SYSTEM_NAME visionOS)
set(CMAKE_OSX_SYSROOT xrsimulator)
set(CMAKE_OSX_DEPLOYMENT_TARGET "1.0" CACHE STRING "Minimum visionOS version")
# visionOS simulator only supports arm64 (Apple Silicon Macs only)
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Simulator architectures")

# Force static builds for visionOS (required for app store, plugins)
set(MGFX_STATIC ON CACHE BOOL "Build static library" FORCE)
set(SDL_SHARED OFF CACHE BOOL "Build SDL as shared library" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build SDL as static library" FORCE)

# Disable features not available or not needed on visionOS
set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "Build examples" FORCE)
set(MGFX_ENABLE_IMGUI OFF CACHE BOOL "ImGui support" FORCE)  # ImGui WebGPU backend requires Cocoa

# SDL3 visionOS-specific settings
set(SDL_CAMERA OFF CACHE BOOL "SDL Camera support" FORCE)

# Tell CMake we're cross-compiling
set(CMAKE_CROSSCOMPILING TRUE)

# Ensure proper Objective-C++ handling
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fobjc-arc")
