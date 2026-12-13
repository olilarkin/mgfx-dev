# WebGL for scripts, on ANGLE. Opt in with MGFX_ENABLE_WEBGL.
#
# Windows: the GPU archive ships ANGLE's DLLs alongside Skia.
# macOS and Linux: ANGLE is built from source and linked into mgfx (see FetchANGLE.cmake).
if(NOT MGFX_ENABLE_WEBGL)
  return()
endif()

if(WIN32)
  if(MGFX_STATIC)
    message(FATAL_ERROR "MGFX_ENABLE_WEBGL needs a shared build on Windows: ANGLE is only available as DLLs")
  endif()
  set(_angle "${SKIA_INCLUDE_DIR}/angle")
  foreach(file "${_angle}/GLES3/gl3.h"
      "${SKIA_LIB_DIR}/libEGL.dll" "${SKIA_LIB_DIR}/libEGL.dll.lib"
      "${SKIA_LIB_DIR}/libGLESv2.dll" "${SKIA_LIB_DIR}/libGLESv2.dll.lib")
    if(NOT EXISTS "${file}")
      message(FATAL_ERROR "MGFX_ENABLE_WEBGL: this Skia archive has no ANGLE (${file} is missing)")
    endif()
  endforeach()
  target_include_directories(mgfx PRIVATE "${_angle}")
  foreach(lib libEGL libGLESv2)
    list(APPEND MGFX_ANGLE_DLLS "${SKIA_LIB_DIR}/${lib}.dll")
    target_link_libraries(mgfx PRIVATE "${SKIA_LIB_DIR}/${lib}.dll.lib")
    add_custom_command(TARGET mgfx POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${SKIA_LIB_DIR}/${lib}.dll" "$<TARGET_FILE_DIR:mgfx>" VERBATIM)
  endforeach()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin" OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID))
  include(cmake/FetchANGLE.cmake)
  mgfx_add_angle()
  target_link_libraries(mgfx PRIVATE mgfx_angle)
  set(_angle "${angle_SOURCE_DIR}/include")
else()
  message(FATAL_ERROR "MGFX_ENABLE_WEBGL is only available on Windows, macOS and Linux")
endif()

target_sources(mgfx PRIVATE src/js/mgfx_js_webgl.cpp)
target_compile_definitions(mgfx PRIVATE MGFX_HAS_WEBGL)
target_include_directories(mgfx PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

# Build the JS enum table from the same GLES version as the backend.
file(STRINGS "${_angle}/GLES3/gl3.h" enums REGEX "^#define GL_[A-Z0-9_]+ +0x[0-9A-Fa-f]+$")
set(constants "")
foreach(enum IN LISTS enums)
  string(REGEX REPLACE "^#define GL_([A-Z0-9_]+) +(.*)$" "\\1: \\2," entry "${enum}")
  string(APPEND constants "${entry}\n")
  if(entry MATCHES "^TEXTURE0:")
    string(APPEND constants ")JS\"\nR\"JS(")
  endif()
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mgfx_gl_enums.inc" CONTENT "R\"JS(${constants})JS\"")
