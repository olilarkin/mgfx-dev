# The Windows GPU archive ships ANGLE alongside Skia. Keep static builds
# self-contained and tolerate custom archives without the optional libraries.
set(_angle "${SKIA_INCLUDE_DIR}/angle")
if(WIN32 AND NOT MGFX_STATIC AND EXISTS "${_angle}/GLES3/gl3.h"
   AND EXISTS "${SKIA_LIB_DIR}/libEGL.dll.lib" AND EXISTS "${SKIA_LIB_DIR}/libGLESv2.dll.lib"
   AND EXISTS "${SKIA_LIB_DIR}/libEGL.dll" AND EXISTS "${SKIA_LIB_DIR}/libGLESv2.dll")
  option(MGFX_ENABLE_WEBGL "Expose experimental ANGLE WebGL bindings to JavaScript" ON)
  if(MGFX_ENABLE_WEBGL)
    target_sources(mgfx PRIVATE src/js/mgfx_js_webgl.cpp)
    target_compile_definitions(mgfx PRIVATE MGFX_HAS_WEBGL)
    target_include_directories(mgfx PRIVATE "${_angle}" "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(lib libEGL libGLESv2)
      list(APPEND MGFX_ANGLE_DLLS "${SKIA_LIB_DIR}/${lib}.dll")
      target_link_libraries(mgfx PRIVATE "${SKIA_LIB_DIR}/${lib}.dll.lib")
      add_custom_command(TARGET mgfx POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${SKIA_LIB_DIR}/${lib}.dll" "$<TARGET_FILE_DIR:mgfx>" VERBATIM)
    endforeach()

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
  endif()
endif()
