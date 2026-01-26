# FetchSkia.cmake - Download and configure prebuilt Skia libraries
#
# This module downloads prebuilt Skia libraries from:
# https://github.com/olilarkin/skia-builder/releases
#
# Creates the following imported targets:
#   skia::skia - Main Skia library with all dependencies
#
# Options:
#   SKIA_USE_GRAPHITE - Use Graphite GPU backend (requires Dawn)
#   SKIA_LOCAL_DIR - Path to local Skia build (skips download if set)
#
# Sharing cached downloads across git worktrees:
#   To avoid re-downloading Skia for each worktree, extract the archive once
#   and point to it with FETCHCONTENT_SOURCE_DIR_SKIA_PREBUILT:
#
#     # Download and extract once:
#     curl -L -o skia.zip https://github.com/olilarkin/skia-builder/releases/download/chrome/m144/skia-build-mac-universal-gpu-release.zip
#     unzip skia.zip -d /path/to/cache && mv /path/to/cache/build /path/to/cache/skia
#
#     # Then configure with:
#     cmake -B build -DFETCHCONTENT_SOURCE_DIR_SKIA_PREBUILT=/path/to/cache/skia ...

include(FetchContent)

set(SKIA_VERSION "chrome/m144" CACHE STRING "Skia version tag to download")
set(SKIA_REPO "olilarkin/skia-builder" CACHE STRING "GitHub repo for Skia builds")
set(SKIA_LOCAL_DIR "" CACHE PATH "Path to local Skia build directory (skips download if set)")

# SHA256 hashes for prebuilt archives (prevents unnecessary re-downloads)
# Update these when SKIA_VERSION changes
# Note: Archive names now include build type suffix (e.g., -release or -debug)
# Release builds
set(SKIA_HASH_mac-universal-gpu-release "7990695504abf0e4b5b05d42616812845d9e72d41b243f347f261ab5fe8cb478")
set(SKIA_HASH_mac-arm64-gpu-release "d495bc4b77fba29e055d9275852401d02998dd5fda0e628050fb72c4c9fce87a")
set(SKIA_HASH_mac-x86_64-gpu-release "a2de3ad8fd20d147603e25ab18dbf62ae67aec43f23c1b9e35f87c0436b66cd8")
set(SKIA_HASH_win-x64-gpu-release "e9335160dd37a63fa649b7a987604fd888ed231b197619bb1ececc08f439c74c")
set(SKIA_HASH_linux-x64-gpu-release "bde9977efb2c796e22a71b0086e2b15961b0ccc7dc4de8559b369229e922ce34")
set(SKIA_HASH_wasm-wasm32-gpu-release "b8aae1439f07ec70d4acc94092bb984b255218d46d36f6e5aa5d35c741b2ee3a")
set(SKIA_HASH_ios-device-arm64-gpu-release "734fc2e978b1737b9cb3e69d2442031702d10cf1635c494cf8ae40acd4a6122a")
set(SKIA_HASH_ios-simulator-arm64-x86_64-gpu-release "b50e33e206b9a98a010ba6fc2554ece39916b8a99f67ff73d8a3fed47659a994")
set(SKIA_HASH_visionos-device-arm64-gpu-release "ff666175220c302510e3fdd334f4ce1de44c3b7a96f051018d695c5ac2c812d5")
set(SKIA_HASH_visionos-simulator-arm64-gpu-release "1318c38c898cb0ffb8c5a72f9b474f841ace178489166a1cbb218925a1f33ffc")
# Debug builds (for Windows /MTd compatibility)
set(SKIA_HASH_win-x64-gpu-debug "124ad4b7fbcb31181c35600678cf655dfbb1bc9c0ddf3e53a9f420e5c98f5fca")
option(SKIA_USE_GRAPHITE "Use Skia Graphite GPU backend with Dawn" ON)

# Auto-select Skia build type to match project build type (for runtime library compatibility)
# On Windows, Debug builds use /MTd and Release builds use /MT - must match Skia
# On other platforms, release Skia works with all build types
if(WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(SKIA_BUILD_TYPE_DEFAULT "debug")
else()
    set(SKIA_BUILD_TYPE_DEFAULT "release")
endif()
set(SKIA_BUILD_TYPE "${SKIA_BUILD_TYPE_DEFAULT}" CACHE STRING "Skia build type (release or debug)")

# Determine platform and architecture
# Archive naming: skia-build-<platform>-<arch>-<variant>-<build_type>.zip
# Note: iOS has no arch in filename (just skia-build-ios-gpu-release.zip)
if(EMSCRIPTEN)
    set(SKIA_PLATFORM "wasm")
    set(SKIA_ARCH "wasm32")
elseif(APPLE)
    if(CMAKE_SYSTEM_NAME STREQUAL "visionOS")
        # visionOS (Apple Vision Pro)
        if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
            set(SKIA_PLATFORM "visionos-simulator")
            set(SKIA_ARCH "arm64")
            set(SKIA_LIB_ARCH "arm64")
        else()
            set(SKIA_PLATFORM "visionos-device")
            set(SKIA_ARCH "arm64")
            set(SKIA_LIB_ARCH "arm64")
        endif()
    elseif(IOS)
        # Detect simulator vs device based on CMAKE_OSX_SYSROOT
        if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
            set(SKIA_PLATFORM "ios-simulator")
            set(SKIA_ARCH "arm64-x86_64")
            set(SKIA_LIB_ARCH "arm64")  # Libs are in arch subdirectory
        else()
            set(SKIA_PLATFORM "ios-device")
            set(SKIA_ARCH "arm64")
            set(SKIA_LIB_ARCH "arm64")
        endif()
    else()
        set(SKIA_PLATFORM "mac")
        set(SKIA_ARCH "universal")  # macOS uses universal binaries (x64 + arm64)
    endif()
elseif(WIN32)
    set(SKIA_PLATFORM "win")
    # Detect Windows architecture
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
        set(SKIA_ARCH "arm64")
    else()
        set(SKIA_ARCH "x64")
    endif()
elseif(UNIX)
    set(SKIA_PLATFORM "linux")
    set(SKIA_ARCH "x64")  # Linux x64 for now
else()
    message(FATAL_ERROR "Unsupported platform for Skia")
endif()
message(STATUS "Skia: Platform=${SKIA_PLATFORM}, Architecture=${SKIA_ARCH}")

# Determine GPU or CPU variant
# - Graphite (default) always needs GPU
# - CPU-only builds possible when SKIA_USE_GRAPHITE=OFF
if(SKIA_USE_GRAPHITE)
    set(SKIA_VARIANT "gpu")
else()
    set(SKIA_VARIANT "cpu")
endif()

# Use local Skia build or download from GitHub
if(SKIA_LOCAL_DIR)
    # Use local Skia build directory
    if(NOT EXISTS "${SKIA_LOCAL_DIR}")
        message(FATAL_ERROR "SKIA_LOCAL_DIR set but directory does not exist: ${SKIA_LOCAL_DIR}")
    endif()
    message(STATUS "Using local Skia build: ${SKIA_LOCAL_DIR}")
    set(SKIA_SOURCE_DIR "${SKIA_LOCAL_DIR}")
else()
    # Build archive name format:
    # skia-build-<platform>-<arch>-<variant>-<build_type>.zip
    # Examples: skia-build-win-x64-gpu-release.zip, skia-build-mac-universal-gpu-release.zip
    # Note: iOS has no arch in filename (skia-build-ios-gpu-release.zip)
    if(SKIA_ARCH)
        set(SKIA_ARCHIVE_NAME "skia-build-${SKIA_PLATFORM}-${SKIA_ARCH}-${SKIA_VARIANT}-${SKIA_BUILD_TYPE}.zip")
    else()
        set(SKIA_ARCHIVE_NAME "skia-build-${SKIA_PLATFORM}-${SKIA_VARIANT}-${SKIA_BUILD_TYPE}.zip")
    endif()
    set(SKIA_DOWNLOAD_URL "https://github.com/${SKIA_REPO}/releases/download/${SKIA_VERSION}/${SKIA_ARCHIVE_NAME}")

    message(STATUS "Fetching Skia from: ${SKIA_DOWNLOAD_URL}")

    # Look up hash for this platform/arch/variant/build_type
    if(SKIA_ARCH)
        set(SKIA_HASH_KEY "${SKIA_PLATFORM}-${SKIA_ARCH}-${SKIA_VARIANT}-${SKIA_BUILD_TYPE}")
    else()
        set(SKIA_HASH_KEY "${SKIA_PLATFORM}-${SKIA_VARIANT}-${SKIA_BUILD_TYPE}")
    endif()

    # Use platform-specific FetchContent name to avoid cache conflicts
    # (iOS device vs simulator, Windows x64 vs arm64, etc.)
    string(REPLACE "-" "_" SKIA_FC_SUFFIX "${SKIA_HASH_KEY}")
    set(SKIA_FC_NAME "skia_prebuilt_${SKIA_FC_SUFFIX}")

    if(DEFINED SKIA_HASH_${SKIA_HASH_KEY})
        message(STATUS "Skia hash: SHA256=${SKIA_HASH_${SKIA_HASH_KEY}}")
        FetchContent_Declare(
            ${SKIA_FC_NAME}
            URL ${SKIA_DOWNLOAD_URL}
            URL_HASH SHA256=${SKIA_HASH_${SKIA_HASH_KEY}}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
    else()
        message(STATUS "Skia: No hash defined for ${SKIA_HASH_KEY}, may re-download if cached")
        FetchContent_Declare(
            ${SKIA_FC_NAME}
            URL ${SKIA_DOWNLOAD_URL}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
    endif()

    FetchContent_MakeAvailable(${SKIA_FC_NAME})

    # Set up paths - the archive extracts with build/ prefix and platform-variant subdirectory
    set(SKIA_SOURCE_DIR ${${SKIA_FC_NAME}_SOURCE_DIR})

    # Handle archive structure: build/include and build/<platform>-<variant>/lib/Release
    if(EXISTS "${SKIA_SOURCE_DIR}/build")
        set(SKIA_SOURCE_DIR "${SKIA_SOURCE_DIR}/build")
    endif()
endif()

set(SKIA_INCLUDE_DIR ${SKIA_SOURCE_DIR}/include)

# Build library directory path - try multiple naming conventions:
# 1. New: <platform>-<arch>-<variant>/lib/<BuildType> (e.g., win-arm64-gpu/lib/Release)
# 2. Old: <platform>-<variant>/lib/<BuildType>/<arch> (e.g., win-gpu/lib/Debug/x64)
# 3. Old: <platform>-<variant>/lib/<BuildType> (e.g., mac-gpu/lib/Release for universal)
# Note: iOS uses SKIA_LIB_ARCH for the subdirectory since SKIA_ARCH is empty in filename
if(SKIA_LIB_ARCH)
    set(SKIA_ARCH_FOR_LIB "${SKIA_LIB_ARCH}")
else()
    set(SKIA_ARCH_FOR_LIB "${SKIA_ARCH}")
endif()

# Map build type to lib subdirectory (Release or Debug)
if(SKIA_BUILD_TYPE STREQUAL "debug")
    set(SKIA_LIB_BUILD_DIR "Debug")
else()
    set(SKIA_LIB_BUILD_DIR "Release")
endif()

set(SKIA_LIB_DIR_NEW "${SKIA_SOURCE_DIR}/${SKIA_PLATFORM}-${SKIA_ARCH_FOR_LIB}-${SKIA_VARIANT}/lib/${SKIA_LIB_BUILD_DIR}")
set(SKIA_LIB_DIR_OLD_ARCH "${SKIA_SOURCE_DIR}/${SKIA_PLATFORM}-${SKIA_VARIANT}/lib/${SKIA_LIB_BUILD_DIR}/${SKIA_ARCH_FOR_LIB}")
set(SKIA_LIB_DIR_OLD "${SKIA_SOURCE_DIR}/${SKIA_PLATFORM}-${SKIA_VARIANT}/lib/${SKIA_LIB_BUILD_DIR}")

if(EXISTS "${SKIA_LIB_DIR_NEW}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_NEW}")
    message(STATUS "Using new naming: ${SKIA_LIB_DIR}")
elseif(EXISTS "${SKIA_LIB_DIR_OLD_ARCH}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_OLD_ARCH}")
    message(STATUS "Using old naming with arch subdir: ${SKIA_LIB_DIR}")
elseif(EXISTS "${SKIA_LIB_DIR_OLD}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_OLD}")
    message(STATUS "Using old naming: ${SKIA_LIB_DIR}")
else()
    # Default to new naming (for download case where directory will be created)
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_NEW}")
endif()

# Dawn headers are in the include directory (for Graphite)
set(SKIA_DAWN_INCLUDE_DIR ${SKIA_INCLUDE_DIR}/third_party/externals/dawn/include)

# Platform-specific library naming
if(WIN32)
    set(SKIA_LIB_PREFIX "")
    set(SKIA_LIB_EXT ".lib")
else()
    set(SKIA_LIB_PREFIX "lib")
    set(SKIA_LIB_EXT ".a")
endif()

# Create imported library for main Skia
add_library(skia_lib STATIC IMPORTED GLOBAL)
set_target_properties(skia_lib PROPERTIES
    IMPORTED_LOCATION "${SKIA_LIB_DIR}/${SKIA_LIB_PREFIX}skia${SKIA_LIB_EXT}"
)

# Create interface library to bundle everything
add_library(skia INTERFACE)
add_library(skia::skia ALIAS skia)

target_include_directories(skia SYSTEM INTERFACE
    ${SKIA_INCLUDE_DIR}
    ${SKIA_INCLUDE_DIR}/include  # Headers use #include "include/core/..."
)

# Add Dawn headers for Graphite builds (NOT for Emscripten - uses emdawnwebgpu)
if(SKIA_USE_GRAPHITE AND EXISTS "${SKIA_DAWN_INCLUDE_DIR}" AND NOT EMSCRIPTEN)
    target_include_directories(skia SYSTEM INTERFACE ${SKIA_DAWN_INCLUDE_DIR})
    message(STATUS "Skia Dawn include dir: ${SKIA_DAWN_INCLUDE_DIR}")
endif()

# Collect all Skia libraries for linking
set(SKIA_ALL_LIBS skia_lib)

# Add optional Skia modules if they exist
foreach(MODULE skshaper skparagraph skunicode_core skunicode_icu sksg skottie svg)
    set(MODULE_LIB "${SKIA_LIB_DIR}/${SKIA_LIB_PREFIX}${MODULE}${SKIA_LIB_EXT}")
    if(EXISTS "${MODULE_LIB}")
        add_library(skia_${MODULE} STATIC IMPORTED GLOBAL)
        set_target_properties(skia_${MODULE} PROPERTIES
            IMPORTED_LOCATION "${MODULE_LIB}"
        )
        list(APPEND SKIA_ALL_LIBS skia_${MODULE})
    endif()
endforeach()

# Linux: Use --start-group/--end-group to handle circular dependencies between static libs
# Also link skia_lib at end to resolve symbols needed by modules
if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    target_link_libraries(skia INTERFACE
        -Wl,--start-group
        ${SKIA_ALL_LIBS}
        skia_lib  # Link again at end - modules depend on main lib
        -Wl,--end-group
    )
else()
    # Other platforms: simple link order (modules before main lib)
    foreach(LIB ${SKIA_ALL_LIBS})
        target_link_libraries(skia INTERFACE ${LIB})
    endforeach()
endif()

# Add Dawn libraries for Graphite builds (bundled with Skia GPU build)
if(SKIA_USE_GRAPHITE)
    # Try dawn_combined first (combined Dawn library from cmake build)
    set(DAWN_COMBINED_PATH "${SKIA_LIB_DIR}/${SKIA_LIB_PREFIX}dawn_combined${SKIA_LIB_EXT}")
    if(EXISTS "${DAWN_COMBINED_PATH}")
        add_library(skia_dawn_combined STATIC IMPORTED GLOBAL)
        set_target_properties(skia_dawn_combined PROPERTIES
            IMPORTED_LOCATION "${DAWN_COMBINED_PATH}"
        )
        target_link_libraries(skia INTERFACE skia_dawn_combined)
        message(STATUS "Found Dawn library: dawn_combined")
    else()
        # Fallback to individual Dawn libraries
        foreach(DAWN_LIB dawn_native dawn_proc dawn_utils webgpu_dawn)
            set(DAWN_LIB_PATH "${SKIA_LIB_DIR}/${SKIA_LIB_PREFIX}${DAWN_LIB}${SKIA_LIB_EXT}")
            if(EXISTS "${DAWN_LIB_PATH}")
                add_library(skia_${DAWN_LIB} STATIC IMPORTED GLOBAL)
                set_target_properties(skia_${DAWN_LIB} PROPERTIES
                    IMPORTED_LOCATION "${DAWN_LIB_PATH}"
                )
                target_link_libraries(skia INTERFACE skia_${DAWN_LIB})
                message(STATUS "Found Dawn library: ${DAWN_LIB}")
            endif()
        endforeach()
    endif()
endif()

# Platform-specific dependencies
if(EMSCRIPTEN)
    # No additional system dependencies for WASM
    # WebGL is provided by the browser
elseif(APPLE)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    find_library(CORETEXT_FRAMEWORK CoreText REQUIRED)
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    find_library(IMAGEIO_FRAMEWORK ImageIO REQUIRED)
    find_library(METAL_FRAMEWORK Metal REQUIRED)
    find_library(APPKIT_FRAMEWORK AppKit)
    find_library(UIKIT_FRAMEWORK UIKit)

    target_link_libraries(skia INTERFACE
        ${COREFOUNDATION_FRAMEWORK}
        ${CORETEXT_FRAMEWORK}
        ${COREGRAPHICS_FRAMEWORK}
        ${IMAGEIO_FRAMEWORK}
        ${METAL_FRAMEWORK}
    )

    if(APPKIT_FRAMEWORK)
        target_link_libraries(skia INTERFACE ${APPKIT_FRAMEWORK})
    endif()
    if(UIKIT_FRAMEWORK)
        target_link_libraries(skia INTERFACE ${UIKIT_FRAMEWORK})
    endif()

    # Dawn/WebGPU needs IOSurface for surface interop
    if(SKIA_USE_GRAPHITE)
        find_library(IOSURFACE_FRAMEWORK IOSurface REQUIRED)
        find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
        target_link_libraries(skia INTERFACE
            ${IOSURFACE_FRAMEWORK}
            ${QUARTZCORE_FRAMEWORK}
        )
    endif()

elseif(WIN32)
    target_link_libraries(skia INTERFACE
        opengl32
        user32
        gdi32
    )
    # Dawn/D3D12 requires additional libraries on Windows
    if(SKIA_USE_GRAPHITE)
        target_link_libraries(skia INTERFACE
            dxguid
            d3d12
            dxgi
        )
    endif()
elseif(UNIX)
    find_package(Freetype REQUIRED)
    find_package(Fontconfig REQUIRED)
    target_link_libraries(skia INTERFACE
        Freetype::Freetype
        Fontconfig::Fontconfig
        GL
        dl
    )
endif()

# Skia compile definitions - these enable API declarations in headers
# Graphite with Dawn backend
target_compile_definitions(skia INTERFACE
    SK_GRAPHITE
    SK_DAWN
)

# Skia headers use GNU extensions, suppress warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(skia INTERFACE
        -Wno-gnu-zero-variadic-macro-arguments
        -Wno-nested-anon-types
        -Wno-gnu-anonymous-struct
    )
endif()

message(STATUS "Skia include dir: ${SKIA_INCLUDE_DIR}")
message(STATUS "Skia library dir: ${SKIA_LIB_DIR}")

# When using Graphite, Skia provides Dawn. Create a 'webgpu' interface target
# so the rest of the project can use it without linking modules/webgpu.
if(SKIA_USE_GRAPHITE AND NOT EMSCRIPTEN)
    if(NOT TARGET webgpu)
        add_library(webgpu INTERFACE)
        # Dawn headers:
        # - webgpu/webgpu.h from third_party/externals/dawn/include
        # - dawn/webgpu.h (generated) from include/dawn
        target_include_directories(webgpu SYSTEM INTERFACE
            ${SKIA_DAWN_INCLUDE_DIR}
            ${SKIA_INCLUDE_DIR}
        )
        # Dawn implementation is already linked via skia::skia
        message(STATUS "Using Skia's bundled Dawn for WebGPU")
    endif()

    # No-op function since Dawn is statically linked with Skia
    function(target_copy_webgpu_binaries Target)
    endfunction()
endif()
