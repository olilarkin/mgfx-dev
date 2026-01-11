# iOS Device Toolchain for MGFX
# Usage: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/ios.cmake ...

set(CMAKE_SYSTEM_NAME iOS)
set(CMAKE_OSX_SYSROOT iphoneos)
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum iOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "iOS architectures")

# Force static builds for iOS (required for app store, plugins)
set(MGFX_STATIC ON CACHE BOOL "Build static library" FORCE)
set(SDL_SHARED OFF CACHE BOOL "Build SDL as shared library" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build SDL as static library" FORCE)

# Disable features not available or not needed on iOS
set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "Build examples" FORCE)

# SDL3 iOS-specific settings
set(SDL_CAMERA OFF CACHE BOOL "SDL Camera support" FORCE)  # Use native AVFoundation instead

# Tell CMake we're cross-compiling
set(CMAKE_CROSSCOMPILING TRUE)

# Ensure proper Objective-C++ handling
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fobjc-arc")
