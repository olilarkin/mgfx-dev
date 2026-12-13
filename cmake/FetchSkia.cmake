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
# Web (Emscripten) builds use the "graphite" wasm archive: Graphite's Dawn
# backend compiled against emdawnwebgpu. It ships its own emdawnwebgpu port and
# a metadata.json naming the Emscripten release, flags and defines a consumer
# must match; all three are applied to the skia::skia and webgpu targets below.
#
# Sharing cached downloads across git worktrees:
#   To avoid re-downloading Skia for each worktree, extract the archive once
#   and point to it with FETCHCONTENT_SOURCE_DIR_SKIA_PREBUILT:
#
#     # Download and extract once:
#     curl -L -o skia.zip https://github.com/olilarkin/skia-builder/releases/download/chrome/m158/skia-build-mac-universal-gpu-release.zip
#     unzip skia.zip -d /path/to/cache && mv /path/to/cache/build /path/to/cache/skia
#
#     # Then configure with:
#     cmake -B build -DFETCHCONTENT_SOURCE_DIR_SKIA_PREBUILT=/path/to/cache/skia ...

include(FetchContent)

# The release the SKIA_HASH_* values below are for. Change them together, and
# MGFX_ANGLE_COMMIT in FetchANGLE.cmake with them.
set(SKIA_PINNED_VERSION "chrome/m158")

# SKIA_VERSION is a cache entry so that it can be overridden (-DSKIA_VERSION=...),
# but a cache entry keeps its value when this file changes. A build directory
# configured before a version bump would go on asking for the old release and
# fail its hash check. So a SKIA_VERSION that is only the default of an earlier
# configure follows the pinned version; one set by hand is kept, and is
# downloaded without the pinned hashes. A cache from before this check has no
# record of its default: there a value that was once the default is taken to be
# one (CMakeCache.txt is only written at the end of the first configure, so a
# -DSKIA_VERSION on a new build directory is never mistaken for it).
set(_SKIA_PAST_DEFAULTS "chrome/m133" "chrome/m144" "chrome/m149" "chrome/m156")
set(SKIA_VERSION "${SKIA_PINNED_VERSION}" CACHE STRING "Skia version tag to download")
set(_skia_stale FALSE)
if(DEFINED _SKIA_DEFAULT_VERSION)
    if(SKIA_VERSION STREQUAL _SKIA_DEFAULT_VERSION)
        set(_skia_stale TRUE)
    endif()
elseif(EXISTS "${CMAKE_BINARY_DIR}/CMakeCache.txt" AND SKIA_VERSION IN_LIST _SKIA_PAST_DEFAULTS)
    set(_skia_stale TRUE)
endif()
if(_skia_stale AND NOT SKIA_VERSION STREQUAL SKIA_PINNED_VERSION)
    message(STATUS "Skia: updating SKIA_VERSION from ${SKIA_VERSION} to ${SKIA_PINNED_VERSION}")
    set_property(CACHE SKIA_VERSION PROPERTY VALUE "${SKIA_PINNED_VERSION}")
    set(SKIA_VERSION "${SKIA_PINNED_VERSION}")
endif()
set(_SKIA_DEFAULT_VERSION "${SKIA_PINNED_VERSION}" CACHE INTERNAL "SKIA_VERSION default at the last configure")

set(SKIA_REPO "olilarkin/skia-builder" CACHE STRING "GitHub repo for Skia builds")
set(SKIA_LOCAL_DIR "" CACHE PATH "Path to local Skia build directory (skips download if set)")

# SHA256 hashes for prebuilt archives (prevents unnecessary re-downloads)
# Update these when SKIA_PINNED_VERSION changes
# Note: Archive names now include build type suffix (e.g., -release or -debug)
# Release builds
set(SKIA_HASH_mac-universal-gpu-release "aa048dcf2df92573a549dbaebbda55ab51959f52a67125dc14d9529cb80c31b0")
set(SKIA_HASH_mac-arm64-gpu-release "7c6979b939967cc0ccee832de32c7680220ff859a05c7e9b4e8f62fc184162ae")
set(SKIA_HASH_mac-x86_64-gpu-release "af70d45d2b48ac030191831840146eeed92f33652edf13206f720a751768a68b")
set(SKIA_HASH_win-x64-gpu-release "667316c89c958959cc113ce3950803fb5df670113296be935963596c73f73e5f")
set(SKIA_HASH_linux-x64-gpu-release "8e39cf2c8b9c70e2a2f39fe56c11fd6f76bf52e4f49ce73916794692bc1f8d2c")
set(SKIA_HASH_wasm-wasm32-graphite-release "38ee4cb4de1b165828db22ab448334004b1e53c5a1c800a6a2b3c1678df2bf64")
set(SKIA_HASH_ios-device-arm64-gpu-release "9f77ee63b32d87f01913cf1ad24f14f7b194da691d9b93c7941807ea2fc3300d")
set(SKIA_HASH_ios-simulator-arm64-x86_64-gpu-release "27c1338c21223d3d27791216822546804b72212f2887e57f95b540eeb98d2d79")
set(SKIA_HASH_visionos-device-arm64-gpu-release "dfd42786e68f2b4119037bc33b128e9430c0b5eb65330af1c2360cf0ddc1d814")
set(SKIA_HASH_visionos-simulator-arm64-gpu-release "eae114159c9ec941a26775352111c5c1571692e11fd595c9218c24771dacb74f")
# Debug builds (for Windows /MTd compatibility)
set(SKIA_HASH_win-x64-gpu-debug "fde439d3222930e99c828b76f89fbcbc1236f4c29bfd8ecceed12ebd5f6d4b6b")
# Dynamic-CRT builds (for Windows /MD, /MDd — selected when CMAKE_MSVC_RUNTIME_LIBRARY is a DLL runtime)
set(SKIA_HASH_win-x64-gpu-md-release "b9f2b2a5a556da0e5b3ba21d38f6a7cb88059171ad17a4724330e2f99c292d7a")
set(SKIA_HASH_win-x64-gpu-md-debug "da94eaf380107b2218da4a638e966d86c292661f6605e8d38ea953b11dec8f9f")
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
if(EMSCRIPTEN)
    # wasm: the "graphite" variant is Graphite's Dawn backend built against
    # emdawnwebgpu (the browser provides WebGPU). The wasm "gpu" variant is
    # Ganesh/WebGL and has no Graphite GPU backend, so it is of no use here.
    if(NOT SKIA_USE_GRAPHITE)
        message(FATAL_ERROR "Skia: web builds require SKIA_USE_GRAPHITE=ON (Graphite on WebGPU)")
    endif()
    set(SKIA_VARIANT "graphite")
elseif(SKIA_USE_GRAPHITE)
    set(SKIA_VARIANT "gpu")
else()
    set(SKIA_VARIANT "cpu")
endif()

# On Windows, a dynamic-CRT (/MD, /MDd) build must use the matching -md
# prebuilts. The md token becomes part of the archive name, hash key, and
# lib directory (e.g. win-gpu-md/lib/Release/x64), all derived from
# SKIA_VARIANT below.
if(WIN32 AND CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
    if(NOT SKIA_VARIANT STREQUAL "gpu")
        message(FATAL_ERROR "Skia: dynamic-CRT prebuilts only exist for the gpu variant (SKIA_USE_GRAPHITE=ON)")
    endif()
    set(SKIA_VARIANT "gpu-md")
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
    # (iOS device vs simulator, Windows x64 vs arm64, etc.). Keep it short:
    # the name appears four times in FetchContent's stamp paths, and long
    # names overflow Windows' 260-char MAX_PATH in deeper build trees.
    string(REPLACE "-" "_" SKIA_FC_SUFFIX "${SKIA_HASH_KEY}")
    set(SKIA_FC_NAME "sk_${SKIA_FC_SUFFIX}")

    if(NOT SKIA_VERSION STREQUAL SKIA_PINNED_VERSION)
        message(STATUS "Skia: SKIA_VERSION ${SKIA_VERSION} is not the pinned ${SKIA_PINNED_VERSION}; downloading without a hash check")
        FetchContent_Declare(
            ${SKIA_FC_NAME}
            URL ${SKIA_DOWNLOAD_URL}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
    elseif(DEFINED SKIA_HASH_${SKIA_HASH_KEY})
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

# iOS/visionOS archives use <os>-gpu/lib/<BuildType>/<device|simulator>-<arch>
# (e.g. ios-gpu/lib/Release/simulator-arm64) — the zip has no arch in its name
# and one archive carries both device and simulator slices.
if(SKIA_PLATFORM MATCHES "^(ios|visionos)-(device|simulator)$")
    set(SKIA_LIB_DIR_APPLE_MOBILE "${SKIA_SOURCE_DIR}/${CMAKE_MATCH_1}-${SKIA_VARIANT}/lib/${SKIA_LIB_BUILD_DIR}/${CMAKE_MATCH_2}-${SKIA_LIB_ARCH}")
endif()

if(SKIA_LIB_DIR_APPLE_MOBILE AND EXISTS "${SKIA_LIB_DIR_APPLE_MOBILE}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_APPLE_MOBILE}")
    message(STATUS "Using iOS/visionOS naming: ${SKIA_LIB_DIR}")
elseif(EXISTS "${SKIA_LIB_DIR_NEW}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_NEW}")
    message(STATUS "Using new naming: ${SKIA_LIB_DIR}")
elseif(EXISTS "${SKIA_LIB_DIR_OLD_ARCH}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_OLD_ARCH}")
    message(STATUS "Using old naming with arch subdir: ${SKIA_LIB_DIR}")
elseif(EXISTS "${SKIA_LIB_DIR_OLD}")
    set(SKIA_LIB_DIR "${SKIA_LIB_DIR_OLD}")
    message(STATUS "Using old naming: ${SKIA_LIB_DIR}")
else()
    # Default (for download case where directory will be created)
    if(SKIA_LIB_DIR_APPLE_MOBILE)
        set(SKIA_LIB_DIR "${SKIA_LIB_DIR_APPLE_MOBILE}")
    else()
        set(SKIA_LIB_DIR "${SKIA_LIB_DIR_NEW}")
    endif()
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
foreach(MODULE skshaper skparagraph skunicode_core skunicode_icu skunicode_libgrapheme sksg skottie svg)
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
    # The browser provides WebGPU; the JS half of the bindings comes from the
    # emdawnwebgpu port packaged next to the archives.
    set(SKIA_WASM_DIR "${SKIA_SOURCE_DIR}/${SKIA_PLATFORM}-${SKIA_VARIANT}")
    set(SKIA_WASM_METADATA_FILE "${SKIA_WASM_DIR}/metadata.json")
    set(SKIA_EMDAWNWEBGPU_PORT "${SKIA_WASM_DIR}/emdawnwebgpu/emdawnwebgpu.port.py")
    if(NOT EXISTS "${SKIA_WASM_METADATA_FILE}" OR NOT EXISTS "${SKIA_EMDAWNWEBGPU_PORT}")
        message(FATAL_ERROR "Skia: ${SKIA_WASM_DIR} is not a wasm graphite package "
                            "(metadata.json and emdawnwebgpu/ expected next to lib/)")
    endif()
    file(READ "${SKIA_WASM_METADATA_FILE}" SKIA_WASM_METADATA)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SKIA_WASM_METADATA_FILE}")

    # The archives only link with the Emscripten release they were built with.
    string(JSON SKIA_WASM_EMSCRIPTEN GET "${SKIA_WASM_METADATA}" emscripten)
    if(NOT EMSCRIPTEN_VERSION VERSION_EQUAL SKIA_WASM_EMSCRIPTEN)
        message(FATAL_ERROR
            "Skia: the wasm archives were built with Emscripten ${SKIA_WASM_EMSCRIPTEN}, "
            "but this is Emscripten ${EMSCRIPTEN_VERSION}.\n"
            "Install the matching release (emsdk install ${SKIA_WASM_EMSCRIPTEN}) or use "
            "`make web-release`, which keeps one in the FetchContent cache.")
    endif()

    # Same defines as the archives: they change the layout of Skia's types.
    # NDEBUG is left to the build type; SK_RELEASE keeps Skia's layout fixed.
    string(JSON SKIA_WASM_DEFINE_COUNT LENGTH "${SKIA_WASM_METADATA}" defines)
    set(SKIA_WASM_DEFINES SK_RELEASE)
    if(SKIA_WASM_DEFINE_COUNT GREATER 0)
        math(EXPR SKIA_WASM_DEFINE_LAST "${SKIA_WASM_DEFINE_COUNT} - 1")
        foreach(i RANGE ${SKIA_WASM_DEFINE_LAST})
            string(JSON SKIA_WASM_DEFINE GET "${SKIA_WASM_METADATA}" defines ${i})
            if(NOT SKIA_WASM_DEFINE STREQUAL "NDEBUG")
                list(APPEND SKIA_WASM_DEFINES "${SKIA_WASM_DEFINE}")
            endif()
        endforeach()
    endif()
    target_compile_definitions(skia INTERFACE ${SKIA_WASM_DEFINES})
    message(STATUS "Skia: wasm graphite package for Emscripten ${SKIA_WASM_EMSCRIPTEN}")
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
    # (onecore provides CompareObjectHandles, used by Dawn's D3D12 SharedFence)
    if(SKIA_USE_GRAPHITE)
        target_link_libraries(skia INTERFACE
            dxguid
            d3d12
            dxgi
            onecore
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

# On the web the 'webgpu' target is the emdawnwebgpu port: <webgpu/webgpu.h> and
# <webgpu/webgpu_cpp.h> when compiling, the WebGPU JS library when linking.
if(EMSCRIPTEN)
    if(NOT TARGET webgpu)
        add_library(webgpu INTERFACE)
        target_compile_options(webgpu INTERFACE "--use-port=${SKIA_EMDAWNWEBGPU_PORT}")
        target_link_options(webgpu INTERFACE "--use-port=${SKIA_EMDAWNWEBGPU_PORT}")
        # Selects the emdawnwebgpu struct names in sdl3webgpu and Dear ImGui.
        target_compile_definitions(webgpu INTERFACE WEBGPU_BACKEND_EMDAWNWEBGPU)
        message(STATUS "Using the emdawnwebgpu port from the Skia package for WebGPU")
    endif()
    target_link_libraries(skia INTERFACE webgpu)

    function(target_copy_webgpu_binaries Target)
    endfunction()
endif()
