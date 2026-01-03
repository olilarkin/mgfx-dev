# FetchSkia.cmake - Download and configure prebuilt Skia libraries
#
# This module downloads prebuilt Skia libraries from:
# https://github.com/olilarkin/skia-builder/releases
#
# Creates the following imported targets:
#   skia::skia - Main Skia library with all dependencies

include(FetchContent)

set(SKIA_VERSION "chrome/m144" CACHE STRING "Skia version tag to download")
set(SKIA_REPO "olilarkin/skia-builder" CACHE STRING "GitHub repo for Skia builds")

# Determine platform-specific archive
if(APPLE)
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

set(SKIA_ARCHIVE_NAME "skia-build-${SKIA_PLATFORM}.zip")
set(SKIA_DOWNLOAD_URL "https://github.com/${SKIA_REPO}/releases/download/${SKIA_VERSION}/${SKIA_ARCHIVE_NAME}")

message(STATUS "Fetching Skia from: ${SKIA_DOWNLOAD_URL}")

FetchContent_Declare(
    skia_prebuilt
    URL ${SKIA_DOWNLOAD_URL}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(skia_prebuilt)

# Set up paths - the archive extracts directly without a 'build' subdirectory
set(SKIA_SOURCE_DIR ${skia_prebuilt_SOURCE_DIR})
set(SKIA_INCLUDE_DIR ${SKIA_SOURCE_DIR}/include)

if(APPLE)
    if(IOS)
        set(SKIA_LIB_DIR ${SKIA_SOURCE_DIR}/ios/lib/Release)
    else()
        set(SKIA_LIB_DIR ${SKIA_SOURCE_DIR}/mac/lib/Release)
    endif()
elseif(WIN32)
    set(SKIA_LIB_DIR ${SKIA_SOURCE_DIR}/win/lib/Release)
else()
    set(SKIA_LIB_DIR ${SKIA_SOURCE_DIR}/linux/lib/Release)
endif()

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

# Platform-specific dependencies
if(APPLE)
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

# Skia compile definitions
target_compile_definitions(skia INTERFACE
    SK_GANESH
    SK_METAL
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
