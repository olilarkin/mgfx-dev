# FetchSkia.cmake - Download and configure prebuilt Skia libraries
#
# This module downloads prebuilt Skia libraries from:
# https://github.com/olilarkin/skia-builder/releases
#
# Creates the following imported targets:
#   skia::skia - Main Skia library with all dependencies
#
# Exports:
#   SKIA_ICU_DATA_FILE - Path to icudtl.dat (for SkParagraph text support)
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
#     curl -L -o skia.zip https://github.com/olilarkin/skia-builder/releases/download/chrome/m144/skia-build-mac-universal-gpu.zip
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
set(SKIA_HASH_mac-universal-gpu "82d5e2a2db3a70a45a8a9626a66bcb69f9be0b66fdf5864e6e945c0c3414096f")
# Add other platform hashes as needed:
# set(SKIA_HASH_win-x64-gpu "...")
# set(SKIA_HASH_win-arm64-gpu "...")
# set(SKIA_HASH_linux-x64-gpu "...")
# set(SKIA_HASH_wasm-wasm32-gpu "...")
option(SKIA_USE_GRAPHITE "Use Skia Graphite GPU backend with Dawn" ON)

# =============================================================================
# Platform and Architecture Detection
# =============================================================================
# skia-builder naming conventions:
#   Archive name: skia-build-{platform}[-{arch}]-{variant}.zip
#     - mac: no arch (universal binary): skia-build-mac-gpu.zip
#     - wasm: no arch: skia-build-wasm-gpu.zip
#     - win/linux/ios: with arch: skia-build-win-x64-gpu.zip, skia-build-linux-x64-gpu.zip
#
#   Library path has arch subdir: win, linux, ios
#   Library path no arch subdir:  mac (universal binary), wasm

if(EMSCRIPTEN)
    set(SKIA_PLATFORM "wasm")
    set(SKIA_ARCH_FOR_PATH "")      # No arch subdir in lib path
    set(SKIA_ARCH_FOR_NAME "")      # No arch in archive name
elseif(APPLE)
    if(IOS)
        set(SKIA_PLATFORM "ios")
        set(SKIA_ARCH_FOR_PATH "arm64") # Has arch subdir (arm64 or x86_64 for sim)
        set(SKIA_ARCH_FOR_NAME "arm64") # Has arch in archive name
    else()
        set(SKIA_PLATFORM "mac")
        set(SKIA_ARCH_FOR_PATH "")      # No arch subdir (universal binary)
        set(SKIA_ARCH_FOR_NAME "")      # No arch in archive name (universal)
    endif()
elseif(WIN32)
    set(SKIA_PLATFORM "win")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
        set(SKIA_ARCH_FOR_PATH "arm64")
        set(SKIA_ARCH_FOR_NAME "arm64")
    else()
        set(SKIA_ARCH_FOR_PATH "x64")
        set(SKIA_ARCH_FOR_NAME "x64")
    endif()
elseif(UNIX)
    set(SKIA_PLATFORM "linux")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        set(SKIA_ARCH_FOR_PATH "arm64")
        set(SKIA_ARCH_FOR_NAME "arm64")
    else()
        set(SKIA_ARCH_FOR_PATH "x64")
        set(SKIA_ARCH_FOR_NAME "x64")
    endif()
else()
    message(FATAL_ERROR "Unsupported platform for Skia")
endif()

message(STATUS "Skia: Platform=${SKIA_PLATFORM}, ArchForPath=${SKIA_ARCH_FOR_PATH}")

# =============================================================================
# Variant Selection (GPU or CPU)
# =============================================================================
if(SKIA_USE_GRAPHITE OR EMSCRIPTEN)
    set(SKIA_VARIANT "gpu")
else()
    set(SKIA_VARIANT "cpu")
endif()

# =============================================================================
# Download or Use Local Build
# =============================================================================
if(SKIA_LOCAL_DIR)
    # Use local Skia build directory
    if(NOT EXISTS "${SKIA_LOCAL_DIR}")
        message(FATAL_ERROR "SKIA_LOCAL_DIR set but directory does not exist: ${SKIA_LOCAL_DIR}")
    endif()
    message(STATUS "Using local Skia build: ${SKIA_LOCAL_DIR}")
    set(SKIA_SOURCE_DIR "${SKIA_LOCAL_DIR}")
else()
    # Build archive name: skia-build-{platform}[-{arch}]-{variant}.zip
    if(SKIA_ARCH_FOR_NAME STREQUAL "")
        set(SKIA_ARCHIVE_NAME "skia-build-${SKIA_PLATFORM}-${SKIA_VARIANT}.zip")
    else()
        set(SKIA_ARCHIVE_NAME "skia-build-${SKIA_PLATFORM}-${SKIA_ARCH_FOR_NAME}-${SKIA_VARIANT}.zip")
    endif()

    set(SKIA_DOWNLOAD_URL "https://github.com/${SKIA_REPO}/releases/download/${SKIA_VERSION}/${SKIA_ARCHIVE_NAME}")
    message(STATUS "Fetching Skia from: ${SKIA_DOWNLOAD_URL}")

    # Look up hash for this platform/arch/variant
    set(SKIA_HASH_KEY "${SKIA_PLATFORM}-${SKIA_ARCH}-${SKIA_VARIANT}")
    if(DEFINED SKIA_HASH_${SKIA_HASH_KEY})
        message(STATUS "Skia hash: SHA256=${SKIA_HASH_${SKIA_HASH_KEY}}")
        FetchContent_Declare(
            skia_prebuilt
            URL ${SKIA_DOWNLOAD_URL}
            URL_HASH SHA256=${SKIA_HASH_${SKIA_HASH_KEY}}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
    else()
        message(STATUS "Skia: No hash defined for ${SKIA_HASH_KEY}, may re-download if cached")
        FetchContent_Declare(
            skia_prebuilt
            URL ${SKIA_DOWNLOAD_URL}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
    endif()

    FetchContent_MakeAvailable(skia_prebuilt)

    # The archive extracts directly (no prefix)
    set(SKIA_SOURCE_DIR "${skia_prebuilt_SOURCE_DIR}")
endif()

# =============================================================================
# Set Up Paths
# =============================================================================
set(SKIA_INCLUDE_DIR "${SKIA_SOURCE_DIR}/include")
set(SKIA_SHARE_DIR "${SKIA_SOURCE_DIR}/share")

# Library path: {platform}-{variant}/lib/Release[/{arch}]
set(SKIA_LIB_BASE "${SKIA_SOURCE_DIR}/${SKIA_PLATFORM}-${SKIA_VARIANT}/lib/Release")
if(SKIA_ARCH_FOR_PATH STREQUAL "")
    set(SKIA_LIB_DIR "${SKIA_LIB_BASE}")
else()
    set(SKIA_LIB_DIR "${SKIA_LIB_BASE}/${SKIA_ARCH_FOR_PATH}")
endif()

# Dawn headers (for Graphite builds)
set(SKIA_DAWN_INCLUDE_DIR "${SKIA_INCLUDE_DIR}/third_party/externals/dawn/include")

# ICU data file (for SkParagraph text support)
set(SKIA_ICU_DATA_FILE "${SKIA_SHARE_DIR}/icudtl.dat")
if(EXISTS "${SKIA_ICU_DATA_FILE}")
    message(STATUS "Found ICU data file: ${SKIA_ICU_DATA_FILE}")
else()
    set(SKIA_ICU_DATA_FILE "")
endif()

# =============================================================================
# Platform-specific Library Naming
# =============================================================================
if(WIN32)
    set(SKIA_LIB_PREFIX "")
    set(SKIA_LIB_EXT ".lib")
else()
    set(SKIA_LIB_PREFIX "lib")
    set(SKIA_LIB_EXT ".a")
endif()

# =============================================================================
# Create Imported Libraries
# =============================================================================

# Main Skia library
add_library(skia_lib STATIC IMPORTED GLOBAL)
set_target_properties(skia_lib PROPERTIES
    IMPORTED_LOCATION "${SKIA_LIB_DIR}/${SKIA_LIB_PREFIX}skia${SKIA_LIB_EXT}"
)

# Interface library to bundle everything
add_library(skia INTERFACE)
add_library(skia::skia ALIAS skia)

target_include_directories(skia INTERFACE
    ${SKIA_INCLUDE_DIR}
    ${SKIA_INCLUDE_DIR}/include  # Headers use #include "include/core/..."
)

# Add Dawn headers for Graphite builds (NOT for Emscripten)
if(SKIA_USE_GRAPHITE AND EXISTS "${SKIA_DAWN_INCLUDE_DIR}" AND NOT EMSCRIPTEN)
    target_include_directories(skia INTERFACE ${SKIA_DAWN_INCLUDE_DIR})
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
# Add Dawn libraries for Graphite builds
if(SKIA_USE_GRAPHITE)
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

# =============================================================================
# Platform-specific Dependencies
# =============================================================================
if(EMSCRIPTEN)
    # No additional system dependencies for WASM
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

# =============================================================================
# Compile Definitions
# =============================================================================
if(SKIA_USE_GRAPHITE)
    target_compile_definitions(skia INTERFACE
        SK_GRAPHITE
        SK_DAWN
    )
else()
    if(EMSCRIPTEN)
        target_compile_definitions(skia INTERFACE
            SK_GANESH
            SK_GL
        )
    elseif(APPLE)
        target_compile_definitions(skia INTERFACE
            SK_GANESH
            SK_METAL
        )
    else()
        target_compile_definitions(skia INTERFACE
            SK_GANESH
            SK_GL
        )
    endif()
endif()

# Suppress warnings from Skia headers
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(skia INTERFACE
        -Wno-gnu-zero-variadic-macro-arguments
        -Wno-nested-anon-types
        -Wno-gnu-anonymous-struct
    )
endif()

# =============================================================================
# Status Output
# =============================================================================
message(STATUS "Skia include dir: ${SKIA_INCLUDE_DIR}")
message(STATUS "Skia library dir: ${SKIA_LIB_DIR}")

# =============================================================================
# WebGPU Interface (for Graphite builds)
# =============================================================================
if(SKIA_USE_GRAPHITE AND NOT EMSCRIPTEN)
    if(NOT TARGET webgpu)
        add_library(webgpu INTERFACE)
        target_include_directories(webgpu INTERFACE
            ${SKIA_DAWN_INCLUDE_DIR}
            ${SKIA_INCLUDE_DIR}
        )
        message(STATUS "Using Skia's bundled Dawn for WebGPU")
    endif()

    # No-op function since Dawn is statically linked with Skia
    function(target_copy_webgpu_binaries Target)
    endfunction()
endif()
