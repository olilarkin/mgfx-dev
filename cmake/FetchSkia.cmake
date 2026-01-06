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

include(FetchContent)

set(SKIA_VERSION "chrome/m144" CACHE STRING "Skia version tag to download")
set(SKIA_REPO "olilarkin/skia-builder" CACHE STRING "GitHub repo for Skia builds")
option(SKIA_USE_GRAPHITE "Use Skia Graphite GPU backend with Dawn" ON)

# Determine platform-specific archive
if(EMSCRIPTEN)
    set(SKIA_PLATFORM "wasm")
elseif(APPLE)
    if(IOS)
        set(SKIA_PLATFORM "ios")
    else()
        set(SKIA_PLATFORM "mac")
    endif()
elseif(WIN32)
    set(SKIA_PLATFORM "win")
elseif(UNIX)
    set(SKIA_PLATFORM "linux")
else()
    message(FATAL_ERROR "Unsupported platform for Skia")
endif()

# Determine GPU or CPU variant
# - Graphite always needs GPU
# - Emscripten always needs GPU (Ganesh/WebGL)
# - Native can use CPU if no GPU backend needed
if(SKIA_USE_GRAPHITE OR EMSCRIPTEN)
    set(SKIA_VARIANT "gpu")
else()
    set(SKIA_VARIANT "cpu")
endif()

set(SKIA_ARCHIVE_NAME "skia-build-${SKIA_PLATFORM}-${SKIA_VARIANT}.zip")
set(SKIA_DOWNLOAD_URL "https://github.com/${SKIA_REPO}/releases/download/${SKIA_VERSION}/${SKIA_ARCHIVE_NAME}")

message(STATUS "Fetching Skia from: ${SKIA_DOWNLOAD_URL}")

FetchContent_Declare(
    skia_prebuilt
    URL ${SKIA_DOWNLOAD_URL}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(skia_prebuilt)

# Set up paths - the archive extracts with build/ prefix and platform-variant subdirectory
set(SKIA_SOURCE_DIR ${skia_prebuilt_SOURCE_DIR})

# Handle archive structure: build/include and build/<platform>-<variant>/lib/Release
if(EXISTS "${SKIA_SOURCE_DIR}/build")
    set(SKIA_SOURCE_DIR "${SKIA_SOURCE_DIR}/build")
endif()

set(SKIA_INCLUDE_DIR ${SKIA_SOURCE_DIR}/include)
set(SKIA_LIB_DIR ${SKIA_SOURCE_DIR}/${SKIA_PLATFORM}-${SKIA_VARIANT}/lib/Release)

# Dawn headers are in the include directory (for Graphite)
set(SKIA_DAWN_INCLUDE_DIR ${SKIA_INCLUDE_DIR}/third_party/externals/dawn/include)

# Create imported library for main Skia
add_library(skia_lib STATIC IMPORTED GLOBAL)
set_target_properties(skia_lib PROPERTIES
    IMPORTED_LOCATION "${SKIA_LIB_DIR}/libskia.a"
)

# Create interface library to bundle everything
add_library(skia INTERFACE)
add_library(skia::skia ALIAS skia)

target_include_directories(skia INTERFACE
    ${SKIA_INCLUDE_DIR}
    ${SKIA_INCLUDE_DIR}/include  # Headers use #include "include/core/..."
)

# Add Dawn headers for Graphite builds (NOT for Emscripten - uses emdawnwebgpu)
if(SKIA_USE_GRAPHITE AND EXISTS "${SKIA_DAWN_INCLUDE_DIR}" AND NOT EMSCRIPTEN)
    target_include_directories(skia INTERFACE ${SKIA_DAWN_INCLUDE_DIR})
    message(STATUS "Skia Dawn include dir: ${SKIA_DAWN_INCLUDE_DIR}")
endif()

# Link main Skia library
target_link_libraries(skia INTERFACE skia_lib)

# Add optional Skia modules if they exist
foreach(MODULE skshaper skparagraph skunicode_core skunicode_icu sksg skottie svg)
    set(MODULE_LIB "${SKIA_LIB_DIR}/lib${MODULE}.a")
    if(EXISTS "${MODULE_LIB}")
        add_library(skia_${MODULE} STATIC IMPORTED GLOBAL)
        set_target_properties(skia_${MODULE} PROPERTIES
            IMPORTED_LOCATION "${MODULE_LIB}"
        )
        target_link_libraries(skia INTERFACE skia_${MODULE})
    endif()
endforeach()

# Add Dawn libraries for Graphite builds (bundled with Skia GPU build)
if(SKIA_USE_GRAPHITE)
    # Try dawn_combined first (combined Dawn library from cmake build)
    set(DAWN_COMBINED_PATH "${SKIA_LIB_DIR}/libdawn_combined.a")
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
            set(DAWN_LIB_PATH "${SKIA_LIB_DIR}/lib${DAWN_LIB}.a")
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
if(SKIA_USE_GRAPHITE)
    # Graphite with Dawn backend
    target_compile_definitions(skia INTERFACE
        SK_GRAPHITE
        SK_DAWN
    )
else()
    # Legacy Ganesh backend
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
        # Windows and Linux use OpenGL for Ganesh
        target_compile_definitions(skia INTERFACE
            SK_GANESH
            SK_GL
        )
    endif()
endif()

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
        target_include_directories(webgpu INTERFACE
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
