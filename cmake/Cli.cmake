if(NOT MGFX_ENABLE_JS OR EMSCRIPTEN OR IOS OR VISIONOS OR ANDROID)
  message(FATAL_ERROR "MGFX_BUILD_CLI requires desktop MGFX with JS and Graphite")
endif()
if(NOT MGFX_STATIC)
  message(FATAL_ERROR "Use MGFX_STATIC=ON for relocatable CLI builds")
endif()

set(p5_adapters host.js sound.js)
add_executable(mgfx_cli tools/cli/main.cpp tools/cli/server.cpp tools/cli/typescript.cpp tools/cli/diagnostics.cpp tools/cli/raster.cpp tools/cli/script_runner.cpp tools/cli/web.cpp)
target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_SINGLE MGFX_CLI_RUNTIME)

# The p5 adapters, which js_canvas_demo reads beside it, as C++ strings.
# Editing one reruns CMake; the header is rewritten only when it changes.
set(content "#pragma once\n#include <string_view>\nnamespace mgfx_cli {\n")
string(APPEND content "inline std::string_view p5Adapter(std::string_view name) {\n")
foreach(script IN LISTS p5_adapters)
  set(file "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/p5/${script}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
  file(READ "${file}" source)
  string(FIND "${source}" ")mgfx_p5\"" clash)
  if(NOT clash EQUAL -1)
    message(FATAL_ERROR "${file} contains the raw string delimiter )mgfx_p5\"")
  endif()
  string(APPEND content "    if (name == \"${script}\") return R\"mgfx_p5(${source})mgfx_p5\";\n")
endforeach()
string(APPEND content "    return {};\n}\n} // namespace mgfx_cli\n")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/cli-generated")
file(WRITE "${generated}/p5_adapters.h.tmp" "${content}")
configure_file("${generated}/p5_adapters.h.tmp" "${generated}/p5_adapters.h" COPYONLY)

# Keep the standalone CLI and the declarations in the source tree in sync.
# Split at line breaks to stay below MSVC's per-literal length limit.
set(declarations "${CMAKE_CURRENT_SOURCE_DIR}/types/mgfx.d.ts")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${declarations}")
file(READ "${declarations}" types)
string(REPLACE "\n" "\n)mgfx_ts\"\nR\"mgfx_ts(" types "${types}")
file(CONFIGURE OUTPUT "${generated}/mgfx_types.h"
  CONTENT [=[#pragma once
inline constexpr char mgfxTypes[] = R"mgfx_ts(@types@)mgfx_ts";
]=] @ONLY)
target_include_directories(mgfx_cli PRIVATE "${generated}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli")

target_include_directories(mgfx_cli SYSTEM PRIVATE "${CHOC_INCLUDE_DIR}")
set_target_properties(mgfx_cli PROPERTIES OUTPUT_NAME mgfx ARCHIVE_OUTPUT_NAME mgfx_cli CXX_STANDARD 20)
target_compile_definitions(mgfx_cli PRIVATE MGFX_VERSION="${PROJECT_VERSION}")
# Use the framework target's actual definitions, including private and
# platform-dependent features that may differ from the requested options.
foreach(feature IN ITEMS WEBGL LABSOUND CAMERA MIDI LINK SVG SKPARAGRAPH SFX VIDEO WEBVIEW IMGUI)
  target_compile_definitions(mgfx_cli PRIVATE
    "MGFX_CLI_${feature}=$<IN_LIST:MGFX_HAS_${feature},$<TARGET_PROPERTY:mgfx,COMPILE_DEFINITIONS>>")
endforeach()
target_treat_all_warnings_as_errors(mgfx_cli)
if(TARGET qjs)
  target_link_libraries(mgfx_cli PRIVATE qjs)
  target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_QUICKJS)
endif()
if(MGFX_ENABLE_WEBGL)
  target_compile_definitions(mgfx_cli PRIVATE MGFX_HAS_WEBGL)
endif()

# The browser runtime for compile's web output: a folder with the mgfx.js,
# mgfx.wasm and resonance_* files of a web build ("make web-runtime"). It is the same for all platforms.
set(MGFX_CLI_WEB_RUNTIME "" CACHE PATH "Optional folder with mgfx.js and mgfx.wasm to embed in the CLI")
if(MGFX_CLI_WEB_RUNTIME)
  set(web_page "${CMAKE_CURRENT_SOURCE_DIR}/tools/wasm/page.html")
  # The last four are for pages that use ResonanceAudio.
  foreach(file IN ITEMS mgfx.js mgfx.wasm resonance_audio.wasm resonance_ambient.bin resonance_reverberant.bin
      resonance_audio.NOTICE.txt)
    set(source "${MGFX_CLI_WEB_RUNTIME}/${file}")
    if(NOT EXISTS "${source}")
      message(FATAL_ERROR "MGFX_CLI_WEB_RUNTIME: ${source} does not exist (run make web-runtime)")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(ARCHIVE_CREATE OUTPUT "${generated}/${file}.gz" PATHS "${source}"
      FORMAT raw COMPRESSION GZip COMPRESSION_LEVEL 9)
  endforeach()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${web_page}")
  set(web_inputs "${web_page}" "${generated}/mgfx.js.gz" "${generated}/mgfx.wasm.gz"
    "${generated}/resonance_audio.wasm.gz" "${generated}/resonance_ambient.bin.gz" "${generated}/resonance_reverberant.bin.gz"
    "${generated}/resonance_audio.NOTICE.txt.gz")
  target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_WEB)
  if(NOT WIN32)  # Windows has them as resources, below
    file(SIZE "${web_page}" web_page_size)
    file(SIZE "${generated}/mgfx.js.gz" web_js_size)
    file(SIZE "${generated}/mgfx.wasm.gz" web_wasm_size)
    file(SIZE "${generated}/resonance_audio.wasm.gz" web_resonance_size)
    file(SIZE "${generated}/resonance_ambient.bin.gz" web_ambient_size)
    file(SIZE "${generated}/resonance_reverberant.bin.gz" web_reverberant_size)
    file(SIZE "${generated}/resonance_audio.NOTICE.txt.gz" web_notice_size)
    file(CONFIGURE OUTPUT "${generated}/web_runtime.h" CONTENT [=[#pragma once
#include <cstddef>
inline constexpr std::size_t webPageSize = @web_page_size@, webJsSize = @web_js_size@, webWasmSize = @web_wasm_size@,
    webResonanceSize = @web_resonance_size@, webAmbientSize = @web_ambient_size@, webReverberantSize = @web_reverberant_size@,
    webNoticeSize = @web_notice_size@;
]=] @ONLY)
    file(CONFIGURE OUTPUT "${generated}/web_runtime.c" CONTENT [=[#ifdef __APPLE__
#define SECTION ".section __TEXT,__const\n"
#define SYMBOL(name) "_" name
#else
#define SECTION ".section .rodata\n"
#define SYMBOL(name) name
#endif
#define EMBED(name, file) __asm__(SECTION ".globl " SYMBOL(name) "\n.balign 16\n" \
    SYMBOL(name) ":\n.incbin \"" file "\"\n.byte 0\n.text\n")
EMBED("mgfx_web_page", "@web_page@");
EMBED("mgfx_web_js", "@generated@/mgfx.js.gz");
EMBED("mgfx_web_wasm", "@generated@/mgfx.wasm.gz");
EMBED("mgfx_web_resonance", "@generated@/resonance_audio.wasm.gz");
EMBED("mgfx_web_ambient", "@generated@/resonance_ambient.bin.gz");
EMBED("mgfx_web_reverberant", "@generated@/resonance_reverberant.bin.gz");
EMBED("mgfx_web_notice", "@generated@/resonance_audio.NOTICE.txt.gz");
]=] @ONLY)
    set_source_files_properties("${generated}/web_runtime.c" PROPERTIES
      OBJECT_DEPENDS "${web_inputs}" COMPILE_OPTIONS "-Wno-pedantic" SKIP_PRECOMPILE_HEADERS ON)
    target_sources(mgfx_cli PRIVATE "${generated}/web_runtime.c")
  endif()
endif()

target_link_libraries(mgfx_cli PRIVATE example_common)
if(APPLE)
  # Camera and microphone access need usage descriptions. The CLI is a plain
  # executable, so embed them in the binary, where installed and extracted copies keep them.
  set(plist "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/Info.plist")
  target_link_options(mgfx_cli PRIVATE "LINKER:-sectcreate,__TEXT,__info_plist,${plist}")
  # Compress the native template since compiled apps also copy the CLI.
  set(saver_dir "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/screensaver")
  set(saver_zip "${generated}/saver-$<CONFIG>.zip")
  add_custom_command(OUTPUT "${saver_zip}"
    COMMAND ${CMAKE_COMMAND} -E rm -f "${saver_zip}"
    COMMAND /usr/bin/zip -qj "${saver_zip}" "$<TARGET_FILE:mgfx_saver_host>"
      "$<TARGET_FILE:screensaver_thumbnail>" "${saver_dir}/Info.plist" "${saver_dir}/package.sh"
    DEPENDS mgfx_saver_host screensaver_thumbnail "${saver_dir}/Info.plist" "${saver_dir}/package.sh"
    VERBATIM)
  target_compile_definitions(mgfx_cli PRIVATE MGFX_SAVER_HOST="$<TARGET_FILE_NAME:mgfx_saver_host>")
  target_sources(mgfx_cli PRIVATE tools/cli/saver_mac.cpp "${saver_zip}")
  target_link_options(mgfx_cli PRIVATE "LINKER:-sectcreate,__DATA_CONST,__mgfx_saver,${saver_zip}")
  set_property(TARGET mgfx_cli APPEND PROPERTY LINK_DEPENDS "${plist}" "${saver_zip}")
endif()

if(CMAKE_SYSTEM_NAME MATCHES "Linux|BSD")
  # XScreenSaver-style savers. libX11 is loaded at run time, so only its headers are needed.
  find_path(MGFX_XLIB_INCLUDE_DIR X11/Xlib.h)
  if(NOT MGFX_XLIB_INCLUDE_DIR)
    message(FATAL_ERROR "The mgfx CLI's Linux screen savers need the X11 headers (libx11-dev, libX11-devel)")
  endif()
  target_sources(mgfx_cli PRIVATE tools/cli/screensaver/SaverLinux.cpp tools/cli/screensaver/X11Window.cpp)
  set_source_files_properties(tools/cli/screensaver/X11Window.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${MGFX_XLIB_INCLUDE_DIR}")
  find_package(Threads REQUIRED)
  target_link_libraries(mgfx_cli PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
endif()

if(WIN32)
  target_sources(mgfx_cli PRIVATE tools/cli/screensaver/Saver.cpp)
  target_link_libraries(mgfx_cli PRIVATE shell32 user32 gdi32)
  target_link_options(mgfx_cli PRIVATE "LINKER:/STACK:8388608")
  enable_language(RC)
  set(resources "")
  set(resource_inputs ${MGFX_ANGLE_DLLS})
  if(MGFX_ENABLE_SKPARAGRAPH AND EXISTS "${SKIA_SOURCE_DIR}/share/icudtl.dat")
    list(APPEND resource_inputs "${SKIA_SOURCE_DIR}/share/icudtl.dat")
    string(APPEND resources "ICU_DATA RCDATA \"${SKIA_SOURCE_DIR}/share/icudtl.dat\"\n")
    target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_ICU)
  endif()
  set(MGFX_CLI_MPV_DLL "" CACHE FILEPATH "Optional libmpv-2.dll to embed in the Windows CLI")
  set(MGFX_CLI_VULKAN_RUNTIME "" CACHE PATH "Optional LunarG x64 runtime components for embedded libmpv")
  if(MGFX_ENABLE_VIDEO AND MGFX_CLI_MPV_DLL)
    list(APPEND resource_inputs "${MGFX_CLI_MPV_DLL}")
    string(APPEND resources "MPV RCDATA \"${MGFX_CLI_MPV_DLL}\"\n")
    target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_EMBED_MPV)
    target_link_options(mgfx_cli PRIVATE "LINKER:/DELAYLOAD:libmpv-2.dll")
    if(MGFX_CLI_VULKAN_RUNTIME)
      set(loader "${MGFX_CLI_VULKAN_RUNTIME}/x64/vulkan-1.dll")
      set(license "${MGFX_CLI_VULKAN_RUNTIME}/VulkanRT-License.txt")
      list(APPEND resource_inputs "${loader}" "${license}")
      string(APPEND resources "VULKAN_LOADER RCDATA \"${loader}\"\nVULKAN_LICENSE RCDATA \"${license}\"\n")
      target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_EMBED_VULKAN)
    endif()
  endif()
  if(MGFX_ENABLE_WEBGL)
    foreach(dll IN LISTS MGFX_ANGLE_DLLS)
      get_filename_component(name "${dll}" NAME)
      get_filename_component(id "${dll}" NAME_WE)
      string(APPEND resources "${id} RCDATA \"${dll}\"\n")
      target_link_options(mgfx_cli PRIVATE "LINKER:/DELAYLOAD:${name}")
    endforeach()
  endif()
  if(MGFX_ENABLE_WEBGL OR (MGFX_ENABLE_VIDEO AND MGFX_CLI_MPV_DLL))
    target_compile_definitions(mgfx_cli PRIVATE MGFX_CLI_EMBED_DLLS)
    target_link_libraries(mgfx_cli PRIVATE delayimp)
  endif()
  if(MGFX_CLI_WEB_RUNTIME)
    list(APPEND resource_inputs ${web_inputs})
    string(APPEND resources "WEB_PAGE RCDATA \"${web_page}\"\n"
      "WEB_JS RCDATA \"${generated}/mgfx.js.gz\"\nWEB_WASM RCDATA \"${generated}/mgfx.wasm.gz\"\n"
      "WEB_RESONANCE RCDATA \"${generated}/resonance_audio.wasm.gz\"\n"
      "WEB_AMBIENT RCDATA \"${generated}/resonance_ambient.bin.gz\"\n"
      "WEB_REVERBERANT RCDATA \"${generated}/resonance_reverberant.bin.gz\"\n"
      "WEB_NOTICE RCDATA \"${generated}/resonance_audio.NOTICE.txt.gz\"\n")
  endif()
  if(resources)
    file(CONFIGURE OUTPUT "${generated}/runtime.rc" CONTENT "${resources}")
    # llvm-rc does not report RCDATA inputs in its dependency file.
    set_source_files_properties("${generated}/runtime.rc" PROPERTIES OBJECT_DEPENDS "${resource_inputs}")
    target_sources(mgfx_cli PRIVATE tools/cli/windows.cpp "${generated}/runtime.rc")
  endif()
endif()

install(TARGETS mgfx_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT cli)

if(MGFX_BUILD_TESTS)
  find_package(Python3 QUIET COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME mgfx_cli_tools COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_tools.py" "$<TARGET_FILE:mgfx_cli>")
    if(TARGET qjs)
      add_test(NAME mgfx_cli_live COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_live.py" "$<TARGET_FILE:mgfx_cli>")
    endif()
  endif()
  add_test(NAME mgfx_cli_diagnostics COMMAND ${CMAKE_COMMAND} "-DCLI=$<TARGET_FILE:mgfx_cli>"
    "-DCAMERA=${MGFX_ENABLE_CAMERA}" "-DWEBGL=${MGFX_ENABLE_WEBGL}" "-DLABSOUND=${MGFX_ENABLE_LABSOUND}"
    "-DVIDEO=${MGFX_ENABLE_VIDEO}" "-DLINK=${MGFX_ENABLE_LINK}" "-DMIDI=${MGFX_ENABLE_MIDI}"
    "-DVIDEO_BACKEND=${MGFX_VIDEO_BACKEND}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_diagnostics.cmake")
  if(MGFX_ENABLE_LABSOUND)
    add_test(NAME mgfx_cli_spatial_audio COMMAND mgfx_cli run --headless "${CMAKE_CURRENT_SOURCE_DIR}/tests/spatial_audio.js")
    set_tests_properties(mgfx_cli_spatial_audio PROPERTIES TIMEOUT 90 ENVIRONMENT "SDL_AUDIO_DRIVER=dummy"
      PASS_REGULAR_EXPRESSION "Spatial audio passed")
  endif()
  add_test(NAME mgfx_cli_raster COMMAND ${CMAKE_COMMAND} "-DCLI=$<TARGET_FILE:mgfx_cli>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_raster.cmake")
endif()

if(MGFX_BUILD_TESTS AND TARGET qjs AND MGFX_ENABLE_SVG)
  add_test(NAME mgfx_cli_bundle COMMAND ${CMAKE_COMMAND} "-DCLI=$<TARGET_FILE:mgfx_cli>"
    "-DWEBGL=${MGFX_ENABLE_WEBGL}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.cmake")
endif()

if(MGFX_BUILD_TESTS AND TARGET qjs)
  if(NOT TARGET screensaver_test AND WIN32)
    add_executable(screensaver_test tools/cli/screensaver/Test.cpp)
    target_compile_features(screensaver_test PRIVATE cxx_std_20)
    target_link_libraries(screensaver_test PRIVATE user32 gdi32)
  elseif(NOT TARGET screensaver_test AND NOT APPLE)
    # Hosts the saver in an X11 window, as XScreenSaver's preview does.
    find_package(X11 REQUIRED)
    add_executable(screensaver_test tools/cli/screensaver/TestLinux.cpp)
    target_compile_features(screensaver_test PRIVATE cxx_std_20)
    target_link_libraries(screensaver_test PRIVATE X11::X11)
  endif()
  add_test(NAME mgfx_cli_screensaver COMMAND ${CMAKE_COMMAND}
    "-DCLI=$<TARGET_FILE:mgfx_cli>" "-DPREVIEW=$<TARGET_FILE:screensaver_test>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_screensaver.cmake")
endif()
