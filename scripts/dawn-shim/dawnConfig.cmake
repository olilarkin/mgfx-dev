# dawnConfig.cmake — Bridge Skia's bundled Dawn to ONNX Runtime's expected targets
#
# ONNX Runtime with onnxruntime_USE_EXTERNAL_DAWN=ON expects these CMake targets:
#   dawn::dawn_headers      - C WebGPU headers (webgpu/webgpu.h)
#   dawn::dawncpp_headers   - C++ WebGPU headers (webgpu/webgpu_cpp.h)
#   dawn::dawn_proc         - Dawn procedure table dispatch
#
# Skia's prebuilt bundles Dawn headers and static libraries but doesn't export
# CMake targets. This shim bridges the gap.
#
# Required variables (passed via cmake_extra_defines in build script):
#   SKIA_DAWN_INCLUDE_DIR  - Path to Dawn headers in Skia build
#   SKIA_DAWN_LIB_DIR      - Path to Dawn libraries in Skia build

if(NOT SKIA_DAWN_INCLUDE_DIR)
    message(FATAL_ERROR "SKIA_DAWN_INCLUDE_DIR must be set when using Dawn shim config")
endif()

if(NOT EXISTS "${SKIA_DAWN_INCLUDE_DIR}/webgpu/webgpu.h")
    message(FATAL_ERROR "Dawn headers not found at ${SKIA_DAWN_INCLUDE_DIR}/webgpu/webgpu.h")
endif()

message(STATUS "Dawn shim: using headers from ${SKIA_DAWN_INCLUDE_DIR}")

# dawn::dawn_headers — C WebGPU header (webgpu/webgpu.h)
if(NOT TARGET dawn::dawn_headers)
    add_library(dawn::dawn_headers INTERFACE IMPORTED)
    set_target_properties(dawn::dawn_headers PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${SKIA_DAWN_INCLUDE_DIR}"
    )
endif()

# dawn::dawncpp_headers — C++ WebGPU header (webgpu/webgpu_cpp.h)
if(NOT TARGET dawn::dawncpp_headers)
    add_library(dawn::dawncpp_headers INTERFACE IMPORTED)
    set_target_properties(dawn::dawncpp_headers PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${SKIA_DAWN_INCLUDE_DIR}"
    )
endif()

# dawn::dawn_proc — Dawn proc table dispatch library
# When using external Dawn, ORT links against dawn_proc for dawnProcSetProcs().
# In Skia's build, this is part of dawn_combined.a (or individual dawn_proc.a).
if(NOT TARGET dawn::dawn_proc)
    if(SKIA_DAWN_LIB_DIR)
        # Try dawn_combined first (Skia's default combined library)
        if(WIN32)
            set(_dawn_lib_prefix "")
            set(_dawn_lib_ext ".lib")
        else()
            set(_dawn_lib_prefix "lib")
            set(_dawn_lib_ext ".a")
        endif()

        set(_dawn_combined "${SKIA_DAWN_LIB_DIR}/${_dawn_lib_prefix}dawn_combined${_dawn_lib_ext}")
        set(_dawn_proc "${SKIA_DAWN_LIB_DIR}/${_dawn_lib_prefix}dawn_proc${_dawn_lib_ext}")

        if(EXISTS "${_dawn_combined}")
            message(STATUS "Dawn shim: using dawn_combined from ${_dawn_combined}")
            add_library(dawn::dawn_proc STATIC IMPORTED)
            set_target_properties(dawn::dawn_proc PROPERTIES
                IMPORTED_LOCATION "${_dawn_combined}"
                INTERFACE_INCLUDE_DIRECTORIES "${SKIA_DAWN_INCLUDE_DIR}"
            )
        elseif(EXISTS "${_dawn_proc}")
            message(STATUS "Dawn shim: using dawn_proc from ${_dawn_proc}")
            add_library(dawn::dawn_proc STATIC IMPORTED)
            set_target_properties(dawn::dawn_proc PROPERTIES
                IMPORTED_LOCATION "${_dawn_proc}"
                INTERFACE_INCLUDE_DIRECTORIES "${SKIA_DAWN_INCLUDE_DIR}"
            )
        else()
            message(WARNING "Dawn shim: no Dawn library found in ${SKIA_DAWN_LIB_DIR}, "
                           "creating header-only target (linking may fail)")
            add_library(dawn::dawn_proc INTERFACE IMPORTED)
            set_target_properties(dawn::dawn_proc PROPERTIES
                INTERFACE_INCLUDE_DIRECTORIES "${SKIA_DAWN_INCLUDE_DIR}"
            )
        endif()
    else()
        # Header-only fallback (proc table provided at runtime by the host app)
        add_library(dawn::dawn_proc INTERFACE IMPORTED)
        set_target_properties(dawn::dawn_proc PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${SKIA_DAWN_INCLUDE_DIR}"
        )
    endif()
endif()

set(dawn_FOUND TRUE)
