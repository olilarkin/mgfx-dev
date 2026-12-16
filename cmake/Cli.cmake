if(NOT MGFX_ENABLE_JS OR NOT SKIA_USE_GRAPHITE OR EMSCRIPTEN OR IOS OR VISIONOS OR ANDROID)
  message(FATAL_ERROR "MGFX_BUILD_CLI requires desktop MGFX with JS and Graphite")
endif()
if(NOT WIN32 AND NOT MGFX_STATIC)
  message(FATAL_ERROR "Use MGFX_STATIC=ON for relocatable CLI builds on macOS and Linux")
endif()

# Keep the launcher independent of MGFX so it can unpack DLLs before loading them.
add_executable(mgfx_cli cli/main.cpp)
set_target_properties(mgfx_cli PROPERTIES OUTPUT_NAME mgfx ARCHIVE_OUTPUT_NAME mgfx_cli CXX_STANDARD 20)
target_compile_definitions(mgfx_cli PRIVATE MGFX_VERSION="${PROJECT_VERSION}")
target_treat_all_warnings_as_errors(mgfx_cli)
if(TARGET qjs)
  target_link_libraries(mgfx_cli PRIVATE qjs)
  target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_QUICKJS)
endif()
if(MGFX_ENABLE_WEBGL)
  target_compile_definitions(mgfx_cli PRIVATE MGFX_HAS_WEBGL)
endif()

add_executable(mgfx_runtime examples/js_canvas/main.cpp)
target_link_libraries(mgfx_runtime PRIVATE example_common)
target_compile_definitions(mgfx_runtime PRIVATE MGFX_CLI_RUNTIME)
set_target_properties(mgfx_runtime PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(mgfx_runtime)
if(APPLE)
  # Camera and microphone access need usage descriptions. The runtime is a plain
  # executable, so embed them in the binary, where installed and extracted copies keep them.
  set(plist "${CMAKE_CURRENT_SOURCE_DIR}/cli/Info.plist")
  target_link_options(mgfx_runtime PRIVATE "LINKER:-sectcreate,__TEXT,__info_plist,${plist}")
  set_property(TARGET mgfx_runtime APPEND PROPERTY LINK_DEPENDS "${plist}")
endif()
if(WIN32)
  target_link_options(mgfx_runtime PRIVATE "LINKER:/STACK:8388608")
  target_link_options(mgfx_cli PRIVATE "LINKER:/STACK:8388608")
endif()
target_copy_sdl3_binaries(mgfx_runtime)
target_copy_mgfx_binaries(mgfx_runtime)
target_copy_webgpu_binaries(mgfx_runtime)
add_dependencies(mgfx_cli mgfx_runtime)

set(runtime_files "$<TARGET_FILE_NAME:mgfx_runtime>")
if(NOT MGFX_STATIC)
  list(APPEND runtime_files "$<TARGET_FILE_NAME:mgfx>" "$<TARGET_FILE_NAME:SDL3::SDL3>")
  foreach(dll IN LISTS MGFX_ANGLE_DLLS)
    get_filename_component(name "${dll}" NAME)
    list(APPEND runtime_files "${name}")
  endforeach()
endif()
if(WIN32 AND EXISTS "${SKIA_SOURCE_DIR}/share/icudtl.dat")
  list(APPEND runtime_files icudtl.dat)
  add_custom_command(TARGET mgfx_runtime POST_BUILD COMMAND ${CMAKE_COMMAND} -E
    copy_if_different "${SKIA_SOURCE_DIR}/share/icudtl.dat" "$<TARGET_FILE_DIR:mgfx_runtime>" VERBATIM)
endif()
foreach(script host.js sound.js)
  set(file "${CMAKE_CURRENT_SOURCE_DIR}/examples/js_canvas/scripts/p5/${script}")
  list(APPEND runtime_files "js_canvas_scripts/p5/${script}")
  set_property(TARGET mgfx_runtime APPEND PROPERTY LINK_DEPENDS "${file}")
  add_custom_command(TARGET mgfx_runtime POST_BUILD COMMAND ${CMAKE_COMMAND} -E
    make_directory "$<TARGET_FILE_DIR:mgfx_runtime>/js_canvas_scripts/p5"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${file}"
    "$<TARGET_FILE_DIR:mgfx_runtime>/js_canvas_scripts/p5" VERBATIM)
endforeach()
string(REPLACE ";" "\", \"" runtime_files "${runtime_files}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cli-$<CONFIG>/runtime_files.h"
  CONTENT "constexpr const char* runtimeFiles[] = {\"${runtime_files}\"};\n")
target_include_directories(mgfx_cli PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/cli-$<CONFIG>")

install(TARGETS mgfx_cli mgfx_runtime RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT cli)
if(NOT MGFX_STATIC)
  install(FILES "$<TARGET_FILE:mgfx>" "$<TARGET_FILE:SDL3::SDL3>" ${MGFX_ANGLE_DLLS}
    DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT cli)
endif()
if(WIN32 AND EXISTS "${SKIA_SOURCE_DIR}/share/icudtl.dat")
  install(FILES "${SKIA_SOURCE_DIR}/share/icudtl.dat" DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT cli)
endif()
install(FILES examples/js_canvas/scripts/p5/host.js examples/js_canvas/scripts/p5/sound.js
  DESTINATION ${CMAKE_INSTALL_BINDIR}/js_canvas_scripts/p5 COMPONENT cli)

if(MGFX_BUILD_TESTS AND TARGET qjs AND MGFX_ENABLE_SVG)
  add_test(NAME mgfx_cli_bundle COMMAND ${CMAKE_COMMAND} "-DCLI=$<TARGET_FILE:mgfx_cli>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.cmake")
endif()
