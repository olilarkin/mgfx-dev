# FetchANGLE.cmake - build ANGLE from source: the Metal backend on macOS, the
# OpenGL backend over the system's EGL on Linux
#
# The Windows Skia archives ship ANGLE's DLLs, the macOS and Linux ones have no
# ANGLE. This builds the same revision from ANGLE's own sources, without
# depot_tools or GN.
# The result is one static library with hidden symbols, linked into mgfx: there
# are no dylibs to distribute, and no GL entry points for a host app to clash with.

include(FetchContent)

# The revision in the DEPS file of Skia's SKIA_PINNED_VERSION branch (angle2).
# Update it together with that version, so that all platforms run the same ANGLE.
set(MGFX_ANGLE_COMMIT 9addc2983b90152f628cfdaea194983b46b254bd)

# Append the files of the named lists in an ANGLE .gni file to <out>, as paths
# below <base>. Reads plain `name = [ ... ]` assignments only: what ANGLE adds
# under conditions is listed in mgfx_add_angle().
function(mgfx_angle_sources out gni base)
  file(READ "${gni}" text)
  string(REGEX REPLACE "#[^\n]*" "" text "${text}")
  set(files ${${out}})
  foreach(name IN LISTS ARGN)
    if(NOT text MATCHES "(^|\n)${name} =[^][]*\\[([^]]*)\\]")
      message(FATAL_ERROR "ANGLE: no source list '${name}' in ${gni}")
    endif()
    string(REGEX MATCHALL "\"[^\"]+\\.(cpp|cc|c|mm)\"" entries "${CMAKE_MATCH_2}")
    foreach(entry IN LISTS entries)
      string(REPLACE "\"" "" entry "${entry}")
      list(APPEND files "${base}/${entry}")
    endforeach()
  endforeach()
  list(REMOVE_DUPLICATES files)
  set(${out} ${files} PARENT_SCOPE)
endfunction()

# Creates the static library mgfx_angle (EGL and OpenGL ES 2/3 on Metal, or on
# desktop OpenGL through the system's libEGL on Linux, which ANGLE opens at run
# time: there is nothing to link against, and Mesa or the NVIDIA driver serves it).
function(mgfx_add_angle)
  if(TARGET mgfx_angle)
    return()
  endif()

  # A sparse, blobless fetch is a few megabytes. The whole repository with its
  # tests is far larger. The commit hash also verifies what is downloaded.
  find_package(Git REQUIRED)
  FetchContent_Declare(angle
    DOWNLOAD_COMMAND ${CMAKE_COMMAND}
      "-DGIT=${GIT_EXECUTABLE}" "-DCOMMIT=${MGFX_ANGLE_COMMIT}" -DDIR=<SOURCE_DIR>
      -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/angle/download.cmake"
    PATCH_COMMAND ${CMAKE_COMMAND} -DDIR=<SOURCE_DIR>
      -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/angle/patch.cmake")
  # There is no CMakeLists.txt in ANGLE, so this only downloads.
  FetchContent_MakeAvailable(angle)
  set(root "${angle_SOURCE_DIR}")
  set(angle_SOURCE_DIR "${root}" PARENT_SCOPE)

  set(sources "")
  mgfx_angle_sources(sources "${root}/src/libGLESv2.gni" "${root}"
    libangle_common_sources libangle_common_shader_state_sources xxhash_sources
    libangle_image_util_sources libangle_gpu_info_util_sources
    libangle_sources libglesv2_entry_point_sources libglesv2_sources libegl_sources)
  mgfx_angle_sources(sources "${root}/src/compiler.gni" "${root}"
    angle_preprocessor_sources angle_translator_sources angle_translator_essl_symbol_table_sources)
  set(platform_files
    common/angle_version_info.cpp
    common/backtrace_utils_noop.cpp
    common/system_utils_posix.cpp
    common/gl_enum_utils.cpp
    common/gl_enum_utils_autogen.cpp
    image_util/AstcDecompressorNoOp.cpp
    libANGLE/capture/FrameCapture_mock.cpp
    libANGLE/capture/serialize_mock.cpp)
  if(APPLE)
    mgfx_angle_sources(sources "${root}/src/libGLESv2.gni" "${root}"
      libangle_gpu_info_util_mac_sources libangle_mac_sources)
    mgfx_angle_sources(sources "${root}/src/compiler.gni" "${root}" angle_translator_lib_msl_sources)
    mgfx_angle_sources(sources "${root}/src/libANGLE/renderer/metal/metal_backend.gni"
      "${root}/src/libANGLE/renderer/metal" metal_backend_sources)
    list(APPEND platform_files
      common/apple_platform_utils.mm
      common/system_utils_apple.cpp
      common/system_utils_mac.cpp
      common/gl/cgl/FunctionsCGL.cpp)
  else()
    mgfx_angle_sources(sources "${root}/src/libGLESv2.gni" "${root}"
      libangle_gpu_info_util_linux_sources)
    mgfx_angle_sources(sources "${root}/src/compiler.gni" "${root}"
      angle_translator_glsl_base_sources angle_translator_glsl_and_vulkan_base_sources
      angle_translator_essl_sources angle_translator_glsl_sources)
    mgfx_angle_sources(sources "${root}/src/libANGLE/renderer/gl/gl_backend.gni"
      "${root}/src/libANGLE/renderer/gl" gl_backend_sources)
    # The EGL part of the GL backend, which gl_backend.gni lists under a condition.
    file(GLOB egl_sources "${root}/src/libANGLE/renderer/gl/egl/*.cpp")
    list(FILTER egl_sources EXCLUDE REGEX "_unittest\\.cpp$")
    list(APPEND sources ${egl_sources})
    list(APPEND platform_files
      common/system_utils_linux.cpp
      common/linux/window_system.cpp
      common/linux/dma_buf_utils.cpp)
  endif()
  foreach(file IN LISTS platform_files)
    list(APPEND sources "${root}/src/${file}")
  endforeach()

  # Headers that ANGLE's build generates with scripts.
  set(generated "${CMAKE_BINARY_DIR}/angle-generated")
  string(SUBSTRING ${MGFX_ANGLE_COMMIT} 0 12 short)
  file(CONFIGURE OUTPUT "${generated}/angle_commit.h" CONTENT
"#define ANGLE_COMMIT_HASH \"${short}\"
#define ANGLE_COMMIT_HASH_SIZE 12
#define ANGLE_COMMIT_DATE \"unknown date\"
#define ANGLE_COMMIT_POSITION 0
")
  file(CONFIGURE OUTPUT "${generated}/ANGLEShaderProgramVersion.h" CONTENT
"#define ANGLE_PROGRAM_VERSION \"${short}\"
#define ANGLE_PROGRAM_VERSION_HASH_SIZE 12
")

  find_package(ZLIB REQUIRED)
  find_package(Threads REQUIRED)
  add_library(mgfx_angle STATIC EXCLUDE_FROM_ALL ${sources})
  set_target_properties(mgfx_angle PROPERTIES
    CXX_STANDARD 20
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
  target_include_directories(mgfx_angle SYSTEM PUBLIC "${root}/include")
  target_include_directories(mgfx_angle PRIVATE
    "${root}/src" "${root}/src/common/base" "${root}/src/common/third_party/xxhash/src"
    "${root}/src/third_party/khronos"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/angle" "${generated}")
  # Empty export macros: ANGLE marks its API for default visibility otherwise.
  target_compile_definitions(mgfx_angle
    PUBLIC ANGLE_STATIC=1 ANGLE_EXPORT= ANGLE_UTIL_EXPORT= EGLAPI= GL_APICALL= GL_API=
    PRIVATE
      $<IF:$<PLATFORM_ID:Darwin>,ANGLE_ENABLE_METAL,ANGLE_ENABLE_OPENGL>
      $<$<NOT:$<PLATFORM_ID:Darwin>>:ANGLE_ENABLE_GL_DESKTOP_BACKEND>
      $<$<NOT:$<PLATFORM_ID:Darwin>>:ANGLE_ENABLE_GLSL>
      $<$<NOT:$<PLATFORM_ID:Darwin>>:ANGLE_ENABLE_ESSL>
      ANGLE_CAPTURE_ENABLED=0 ANGLE_OUTSIDE_WEBKIT
      ANGLE_IS_64_BIT_CPU
      EGL_EGL_PROTOTYPES=1 EGL_EGLEXT_PROTOTYPES GL_GLES_PROTOTYPES=1 GL_GLEXT_PROTOTYPES
      GL_SILENCE_DEPRECATION
      LIBANGLE_IMPLEMENTATION LIBGLESV2_IMPLEMENTATION LIBEGL_IMPLEMENTATION)
  target_link_libraries(mgfx_angle PRIVATE ZLIB::ZLIB Threads::Threads)
  if(APPLE)
    target_compile_options(mgfx_angle PRIVATE -w $<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-fno-objc-arc>)
    target_link_libraries(mgfx_angle PRIVATE
      "-framework Cocoa" "-framework CoreGraphics" "-framework IOKit"
      "-framework IOSurface" "-framework Metal" "-framework QuartzCore")
  else()
    target_compile_options(mgfx_angle PRIVATE -w)
    target_link_libraries(mgfx_angle PRIVATE ${CMAKE_DL_LIBS})
  endif()
endfunction()
