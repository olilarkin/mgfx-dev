# iOS Simulator Toolchain for MGFX
# Usage: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/ios-simulator.cmake ...

set(CMAKE_SYSTEM_NAME iOS)
set(CMAKE_OSX_SYSROOT iphonesimulator)
set(CMAKE_OSX_DEPLOYMENT_TARGET "16.4" CACHE STRING "Minimum iOS version")
# Support both Apple Silicon and Intel Macs for simulator
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Simulator architectures")

# Force static builds for iOS (required for app store, plugins)
set(MGFX_STATIC ON CACHE BOOL "Build static library" FORCE)
set(SDL_SHARED OFF CACHE BOOL "Build SDL as shared library" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build SDL as static library" FORCE)

# Disable features not available or not needed on iOS
set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "Build examples" FORCE)
set(MGFX_ENABLE_IMGUI OFF CACHE BOOL "ImGui support" FORCE)  # ImGui WebGPU backend requires Cocoa
set(MGFX_ENABLE_JS OFF CACHE BOOL "JavaScript support" FORCE)  # CHOC FileWatcher requires FSEvents (macOS)

# SDL3 iOS-specific settings
set(SDL_CAMERA OFF CACHE BOOL "SDL Camera support" FORCE)

# Tell CMake we're cross-compiling
set(CMAKE_CROSSCOMPILING TRUE)

# Ensure proper Objective-C++ handling
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fobjc-arc")
