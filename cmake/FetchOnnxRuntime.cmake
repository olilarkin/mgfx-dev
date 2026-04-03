# FetchOnnxRuntime.cmake - Download pre-built ONNX Runtime or use user-provided build
#
# This module downloads pre-built ONNX Runtime C API packages from:
# https://github.com/microsoft/onnxruntime/releases
#
# Creates the following imported target:
#   onnxruntime::onnxruntime - ONNX Runtime shared library
#
# Options:
#   ONNXRUNTIME_ROOT    - Path to user-built ONNX Runtime (skips download)
#   ONNXRUNTIME_VERSION - Version to download (default: 1.24.4)
#
# Note: Pre-built packages include CPU EP only. For WebGPU EP, build from source
# using scripts/build-ort-webgpu.sh and set ONNXRUNTIME_ROOT to the output.
#
# Functions:
#   target_copy_onnxruntime_binaries(Target) - Copy ORT shared lib next to executable

include(FetchContent)

set(ONNXRUNTIME_VERSION "1.24.4" CACHE STRING "ONNX Runtime version to download")
set(ONNXRUNTIME_ROOT "" CACHE PATH "Path to user-built ONNX Runtime (skips download)")

if(ONNXRUNTIME_ROOT)
    # User-provided ORT (potentially with WebGPU EP)
    message(STATUS "Using user-provided ONNX Runtime: ${ONNXRUNTIME_ROOT}")
    set(ORT_DIR "${ONNXRUNTIME_ROOT}")
else()
    # Download pre-built ORT from GitHub releases
    if(APPLE)
        if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
            set(ORT_PLATFORM "osx-x86_64")
        else()
            set(ORT_PLATFORM "osx-arm64")
        endif()
        set(ORT_EXT "tgz")
    elseif(WIN32)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64")
            set(ORT_PLATFORM "win-arm64")
        else()
            set(ORT_PLATFORM "win-x64")
        endif()
        set(ORT_EXT "zip")
    elseif(UNIX)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
            set(ORT_PLATFORM "linux-aarch64")
        else()
            set(ORT_PLATFORM "linux-x64")
        endif()
        set(ORT_EXT "tgz")
    else()
        message(FATAL_ERROR "Unsupported platform for ONNX Runtime pre-built download")
    endif()

    set(ORT_ARCHIVE "onnxruntime-${ORT_PLATFORM}-${ONNXRUNTIME_VERSION}")
    set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v${ONNXRUNTIME_VERSION}/${ORT_ARCHIVE}.${ORT_EXT}")

    message(STATUS "Downloading ONNX Runtime ${ONNXRUNTIME_VERSION} for ${ORT_PLATFORM}")

    FetchContent_Declare(onnxruntime_prebuilt
        URL "${ORT_URL}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(onnxruntime_prebuilt)
    set(ORT_DIR "${onnxruntime_prebuilt_SOURCE_DIR}")
endif()

# Create imported target
if(NOT TARGET onnxruntime::onnxruntime)
    # Find include directory — layout differs between pre-built and source builds:
    #   Pre-built: include/onnxruntime_c_api.h
    #   Source:    include/onnxruntime/core/session/onnxruntime_c_api.h
    if(EXISTS "${ORT_DIR}/include/onnxruntime_c_api.h")
        set(ORT_INCLUDE_DIR "${ORT_DIR}/include")
    elseif(EXISTS "${ORT_DIR}/include/onnxruntime/core/session/onnxruntime_c_api.h")
        set(ORT_INCLUDE_DIR "${ORT_DIR}/include/onnxruntime/core/session")
    else()
        message(FATAL_ERROR "ONNX Runtime headers not found in ${ORT_DIR}/include\n"
                "Expected onnxruntime_c_api.h in include directory.")
    endif()

    add_library(onnxruntime_lib SHARED IMPORTED GLOBAL)

    # Find the shared library
    if(APPLE)
        set(ORT_LIB_NAME "libonnxruntime.dylib")
        set(ORT_LIB_VERSIONED "libonnxruntime.${ONNXRUNTIME_VERSION}.dylib")
    elseif(WIN32)
        set(ORT_LIB_NAME "onnxruntime.dll")
        set(ORT_IMPLIB_NAME "onnxruntime.lib")
    else()
        set(ORT_LIB_NAME "libonnxruntime.so")
    endif()

    # Check lib/ directory
    set(ORT_LIB_DIR "${ORT_DIR}/lib")
    if(NOT EXISTS "${ORT_LIB_DIR}")
        # Some source builds put output in build/Release/
        set(ORT_LIB_DIR "${ORT_DIR}")
    endif()

    if(APPLE)
        # Prefer versioned dylib, fall back to symlink
        if(EXISTS "${ORT_LIB_DIR}/${ORT_LIB_VERSIONED}")
            set(ORT_LIB_PATH "${ORT_LIB_DIR}/${ORT_LIB_VERSIONED}")
        else()
            set(ORT_LIB_PATH "${ORT_LIB_DIR}/${ORT_LIB_NAME}")
        endif()
    elseif(WIN32)
        set(ORT_LIB_PATH "${ORT_LIB_DIR}/${ORT_LIB_NAME}")
    else()
        set(ORT_LIB_PATH "${ORT_LIB_DIR}/${ORT_LIB_NAME}")
    endif()

    if(NOT EXISTS "${ORT_LIB_PATH}")
        message(FATAL_ERROR "ONNX Runtime library not found at ${ORT_LIB_PATH}")
    endif()

    set_target_properties(onnxruntime_lib PROPERTIES
        IMPORTED_LOCATION "${ORT_LIB_PATH}"
    )

    if(WIN32 AND EXISTS "${ORT_LIB_DIR}/${ORT_IMPLIB_NAME}")
        set_target_properties(onnxruntime_lib PROPERTIES
            IMPORTED_IMPLIB "${ORT_LIB_DIR}/${ORT_IMPLIB_NAME}"
        )
    endif()

    if(APPLE)
        set_target_properties(onnxruntime_lib PROPERTIES
            IMPORTED_SONAME "@rpath/${ORT_LIB_VERSIONED}"
        )
    endif()

    # Create alias with include directories
    add_library(onnxruntime INTERFACE)
    add_library(onnxruntime::onnxruntime ALIAS onnxruntime)
    target_link_libraries(onnxruntime INTERFACE onnxruntime_lib)
    target_include_directories(onnxruntime SYSTEM INTERFACE "${ORT_INCLUDE_DIR}")

    message(STATUS "ONNX Runtime library: ${ORT_LIB_PATH}")
    message(STATUS "ONNX Runtime include: ${ORT_INCLUDE_DIR}")

    # Store paths for copy function
    set(ONNXRUNTIME_LIB_DIR "${ORT_LIB_DIR}" CACHE INTERNAL "")
endif()

# Copy ORT shared library next to the target executable
function(target_copy_onnxruntime_binaries Target)
    if(WIN32)
        add_custom_command(TARGET ${Target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ONNXRUNTIME_LIB_DIR}/onnxruntime.dll"
                "$<TARGET_FILE_DIR:${Target}>"
            COMMENT "Copying onnxruntime.dll"
        )
    elseif(APPLE)
        # Copy dylib and fix rpath
        add_custom_command(TARGET ${Target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ONNXRUNTIME_LIB_DIR}/libonnxruntime.${ONNXRUNTIME_VERSION}.dylib"
                "$<TARGET_FILE_DIR:${Target}>/libonnxruntime.${ONNXRUNTIME_VERSION}.dylib"
            COMMAND ${CMAKE_COMMAND} -E create_symlink
                "libonnxruntime.${ONNXRUNTIME_VERSION}.dylib"
                "$<TARGET_FILE_DIR:${Target}>/libonnxruntime.dylib"
            COMMENT "Copying libonnxruntime.dylib"
        )
        # Set rpath on the executable to find the dylib
        set_target_properties(${Target} PROPERTIES
            BUILD_RPATH "@executable_path"
            INSTALL_RPATH "@executable_path"
        )
    else()
        add_custom_command(TARGET ${Target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ONNXRUNTIME_LIB_DIR}/libonnxruntime.so"
                "$<TARGET_FILE_DIR:${Target}>/libonnxruntime.so"
            COMMENT "Copying libonnxruntime.so"
        )
        set_target_properties(${Target} PROPERTIES
            BUILD_RPATH "$ORIGIN"
            INSTALL_RPATH "$ORIGIN"
        )
    endif()
endfunction()
