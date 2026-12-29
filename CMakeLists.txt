cmake_minimum_required(VERSION 3.25)
project(mygraphics-examples VERSION 0.0.6 LANGUAGES C CXX)

# Detect visionOS (CMAKE_SYSTEM_NAME is "visionOS" when building for Vision Pro)
if(CMAKE_SYSTEM_NAME STREQUAL "visionOS")
    set(VISIONOS TRUE)
endif()

# Emscripten/web builds: Skia Graphite on the browser's WebGPU (emdawnwebgpu).
# Everything links statically into one wasm module.
if(EMSCRIPTEN)
    set(MGFX_STATIC ON CACHE BOOL "" FORCE)
    # One exception and setjmp ABI for every object in the module. The Skia
    # archives use wasm SjLj (-sSUPPORT_LONGJMP=wasm), which rules out
    # Emscripten's JS-based exceptions, so C++ exceptions are wasm exceptions.
    add_compile_options(-fwasm-exceptions -sSUPPORT_LONGJMP=wasm)
    add_link_options(-fwasm-exceptions -sSUPPORT_LONGJMP=wasm)
endif()

include(FetchContent)
include(cmake/utils.cmake)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(MgfxResources)

# Options
option(MGFX_BUILD_CLI "Build the native mgfx JavaScript CLI and packager" OFF)
if(MGFX_BUILD_CLI)
  # Defaults for a fresh CLI build. Allow smaller builds via explicit overrides.
  foreach(feature CAMERA WEBGL LABSOUND)
    set(MGFX_ENABLE_${feature} ON CACHE BOOL "Enable ${feature} in the CLI runtime")
  endforeach()
  set(MGFX_STATIC ON CACHE BOOL "Link the CLI runtime statically")
endif()
option(MGFX_STATIC "Build with static linking (for plugin distribution)" OFF)
option(MGFX_ENABLE_IMGUI "Enable Dear ImGui integration" ON)
if(DEFINED SKIA_USE_GRAPHITE AND NOT SKIA_USE_GRAPHITE)
  message(FATAL_ERROR "SKIA_USE_GRAPHITE=OFF is not supported: MGFX always renders with Skia Graphite")
endif()
option(MGFX_ENABLE_SVG "Enable SVG support (requires libsvg.a from Skia)" ON)
option(MGFX_ENABLE_SKPARAGRAPH "Enable SkParagraph rich text layout" ON)
option(MGFX_ENABLE_JS "Enable JavaScript support for scripting (uses QuickJS via jsengine)" ON)
option(MGFX_ENABLE_LABSOUND "Enable native Web Audio bindings for JavaScript via LabSound" OFF)
option(MGFX_ENABLE_WEBGL "Enable experimental WebGL for JavaScript via ANGLE (Windows and macOS)" OFF)
option(MGFX_ENABLE_JS_V8 "Enable V8 JavaScript engine backend (high-performance JIT)" OFF)
option(MGFX_ENABLE_JS_JSC "Enable JavaScriptCore engine backend (Apple platforms only, zero-cost)" OFF)
option(MGFX_ENABLE_VIDEO "Enable video playback (AVFoundation on Apple, libmpv elsewhere)" OFF)
if(APPLE)
  set(MGFX_VIDEO_BACKEND "avfoundation" CACHE STRING "Video playback backend: avfoundation or mpv")
else()
  set(MGFX_VIDEO_BACKEND "mpv" CACHE STRING "Video playback backend: avfoundation or mpv")
endif()
set_property(CACHE MGFX_VIDEO_BACKEND PROPERTY STRINGS avfoundation mpv)
option(MGFX_ENABLE_CAMERA "Enable camera capture support via SDL3" OFF)
option(MGFX_ENABLE_MIDI "Enable native MIDI device I/O via libremidi" OFF)
option(MGFX_ENABLE_LINK "Enable Ableton Link synchronization for the beat clock" OFF)
option(MGFX_ENABLE_SFX "Enable simple sound effects via SDL3 audio" ON)
option(MGFX_ENABLE_PLAYER "Enable audio player with transport controls via SDL3 audio" ON)
option(MGFX_ENABLE_MARKDOWN "Enable Markdown rendering support (requires SkParagraph)" ON)
# Published source trees have no examples folder.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/CMakeLists.txt")
  set(MGFX_HAS_EXAMPLES ON)
else()
  set(MGFX_HAS_EXAMPLES OFF)
endif()
option(MGFX_BUILD_EXAMPLES "Build example applications" ${MGFX_HAS_EXAMPLES})
if(MGFX_BUILD_EXAMPLES AND NOT MGFX_HAS_EXAMPLES)
  message(FATAL_ERROR "MGFX_BUILD_EXAMPLES needs the examples folder, which this source tree does not have")
endif()
option(MGFX_BUILD_SCREENSAVER "Build the macOS or Windows JavaScript screen saver" OFF)
option(MGFX_FETCH_SPONZA "Download the Sponza glTF scene (~53 MB) for the WebGPU demo" ON)
option(MGFX_ENABLE_TRACING "Enable Perfetto tracing for performance profiling" OFF)
option(MGFX_ENABLE_WEBVIEW "Enable WebView support (WKWebView on macOS, WebView2 on Windows, WebKitGTK on Linux)" ON)
option(MGFX_ENABLE_RTSAN "Enable RealtimeSanitizer for audio thread safety checking" OFF)

if(MGFX_BUILD_SCREENSAVER OR (MGFX_BUILD_CLI AND CMAKE_SYSTEM_NAME STREQUAL "Darwin"))
  if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    enable_language(OBJCXX OBJC)
  elseif(NOT WIN32)
    message(FATAL_ERROR "MGFX_BUILD_SCREENSAVER requires macOS or Windows")
  endif()
  if(NOT MGFX_STATIC OR NOT MGFX_ENABLE_JS)
    message(FATAL_ERROR "The screen saver requires MGFX_STATIC and MGFX_ENABLE_JS")
  endif()
endif()

# On Windows, default to the static runtime to match the /MT Skia prebuilts.
# Callers that need the dynamic CRT (e.g. wclap-bridge, which must be /MD) can
# pre-set CMAKE_MSVC_RUNTIME_LIBRARY; FetchSkia then selects the -md prebuilts.
if(WIN32 AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(FETCHCONTENT_QUIET OFF)

# Executables find libmgfx and SDL next to themselves (target_copy_*_binaries),
# so a build tree still runs after it is moved or archived, as the CI release
# archives are.
if(APPLE)
  list(APPEND CMAKE_BUILD_RPATH "@executable_path")
elseif(UNIX AND NOT EMSCRIPTEN)
  set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
  list(APPEND CMAKE_BUILD_RPATH "$ORIGIN")
endif()

# Static libraries (imgui, jsengine, ...) are linked into libmgfx.so or a plugin,
# so they must be position-independent. macOS and Windows do this anyway; Linux does not.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Configure SDL3 build type before adding subdirectory
if (MGFX_STATIC)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(WEBGPU_LINK_TYPE "STATIC" CACHE STRING "" FORCE)
else()
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(WEBGPU_LINK_TYPE "SHARED" CACHE STRING "" FORCE)
endif()

# Each plug-in linking the same archive needs its own Cocoa classes.
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(SDL_COCOA_DYNAMIC_CLASSES ${MGFX_STATIC} CACHE BOOL "" FORCE)
endif()

# Dependencies
add_subdirectory(modules/SDL)
# Keep SDL device updates and temporary event cleanup independent of the
# host-owned AppKit, UIKit and Win32 message loops.
if(APPLE OR WIN32)
  if(MGFX_STATIC)
    target_sources(SDL3-static PRIVATE src/core/mgfx_sdl_embed.c)
  else()
    target_sources(SDL3-shared PRIVATE src/core/mgfx_sdl_embed.c)
  endif()
endif()
if(CMAKE_C_COMPILER_LAUNCHER MATCHES "ccache")
  # ccache bypasses compilations using SDL's precompiled header by default.
  foreach(sdl_target SDL3-static SDL3-shared)
    if(TARGET ${sdl_target})
      set_property(TARGET ${sdl_target} PROPERTY DISABLE_PRECOMPILE_HEADERS ON)
    endif()
  endforeach()
endif()

if (MGFX_STATIC)
  function(target_copy_sdl3_binaries Target)
    # No need to copy - statically linked
  endfunction()
else()
  # On ELF platforms the loader looks for the soname (libSDL3.so.0), not the
  # versioned file it points to.
  if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    set(MGFX_SDL3_RUNTIME_FILE "$<TARGET_SONAME_FILE:SDL3::SDL3>")
  else()
    set(MGFX_SDL3_RUNTIME_FILE "$<TARGET_FILE:SDL3::SDL3>")
  endif()
  function(target_copy_sdl3_binaries Target)
    add_custom_command(
      TARGET ${Target}
      POST_BUILD
      COMMAND
        ${CMAKE_COMMAND}
        -E copy_if_different
        ${MGFX_SDL3_RUNTIME_FILE}
        $<TARGET_FILE_DIR:${Target}>
    )
  endfunction()
endif()

# Fallback no-op if target_copy_webgpu_binaries not defined by webgpu module or FetchSkia
if(NOT COMMAND target_copy_webgpu_binaries)
  function(target_copy_webgpu_binaries Target)
  endfunction()
endif()

# Helper to copy mgfx shared library
if(MGFX_STATIC)
  function(target_copy_mgfx_binaries Target)
    # No need to copy - statically linked
  endfunction()
else()
  function(target_copy_mgfx_binaries Target)
    add_custom_command(
      TARGET ${Target}
      POST_BUILD
      COMMAND
        ${CMAKE_COMMAND}
        -E copy_if_different
        $<TARGET_FILE:mgfx>
        ${MGFX_ANGLE_DLLS}
        $<TARGET_FILE_DIR:${Target}>
    )
  endfunction()
endif()

# Skia 2D graphics library (must be before sdl3webgpu so webgpu target exists)
# When using Graphite, this creates the 'webgpu' interface target from Skia's bundled Dawn
include(FetchSkia)

# jsengine library for JavaScript support (replaces CHOC's QuickJS wrapper)
if(MGFX_ENABLE_JS)
  # Disable jsengine tests for iOS/visionOS (can't run cross-compiled tests)
  if(IOS OR VISIONOS)
    set(JSENGINE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  endif()

  # Pass backend options to jsengine (V8 > JSC > QuickJS priority)
  if(MGFX_ENABLE_JS_V8)
    set(JSENGINE_BACKEND_V8 ON CACHE BOOL "" FORCE)
  elseif(MGFX_ENABLE_JS_JSC)
    if(APPLE)
      set(JSENGINE_BACKEND_JSC ON CACHE BOOL "" FORCE)
    else()
      message(WARNING "JavaScriptCore is only available on Apple platforms, falling back to QuickJS")
    endif()
  endif()
  add_subdirectory(modules/jsengine)
  if(TARGET qjs)
    include(QuickJSArgumentsFix)
  endif()
endif()

# CHOC library (header-only, still used for JSON parsing and other utilities)
set(CHOC_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/modules/choc)

# cmark (CommonMark parser) for markdown support
if(MGFX_ENABLE_MARKDOWN AND MGFX_ENABLE_SKPARAGRAPH)
  include(FetchCmark)
endif()

# Perfetto SDK for tracing (optional)
if(MGFX_ENABLE_TRACING)
  FetchContent_Declare(
    perfetto
    GIT_REPOSITORY https://android.googlesource.com/platform/external/perfetto
    GIT_TAG v48.1
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(perfetto)

  # Create a library target for Perfetto's amalgamated SDK
  add_library(perfetto STATIC ${perfetto_SOURCE_DIR}/sdk/perfetto.cc)
  target_include_directories(perfetto PUBLIC ${perfetto_SOURCE_DIR}/sdk)
  target_compile_features(perfetto PUBLIC cxx_std_17)
  # Perfetto needs pthread on Unix
  if(UNIX AND NOT APPLE)
    target_link_libraries(perfetto PUBLIC pthread)
  endif()
endif()

# RTSan standalone library for real-time safety checking (optional)
if(MGFX_ENABLE_RTSAN)
  FetchContent_Declare(
    rtsan
    GIT_REPOSITORY https://github.com/izzyreal/rtsan-libs-cmake.git
    GIT_TAG main
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(rtsan)
endif()

# The sdl3webgpu target
# NB: We specify a second argument only because this is an out-of-tree
# directory, no need to do this in your case.
add_subdirectory(modules/sdl3webgpu)

# Helper function to configure Emscripten targets
function(configure_emscripten_target Target)
  if(EMSCRIPTEN)
    set_target_properties(${Target} PROPERTIES SUFFIX ".html")
    set_property(GLOBAL APPEND PROPERTY MGFX_WEB_EXAMPLES ${Target})
    # No Asyncify: tools/wasm/mgfx_pre.js (linked in through the mgfx target) has the
    # GPU device ready before main() runs, and run() waits for the browser
    # between frames with JSPI (linked in through example_common).
    target_link_options(${Target} PRIVATE
      -sALLOW_MEMORY_GROWTH=1
      --shell-file ${CMAKE_SOURCE_DIR}/cmake/shell.html
    )
    # Relink (regenerate the page) when the shell changes
    set_property(TARGET ${Target} APPEND PROPERTY LINK_DEPENDS ${CMAKE_SOURCE_DIR}/cmake/shell.html)
  endif()
endfunction()

# Web builds: package a file or a directory into an example's virtual
# filesystem. (On the native platforms the examples find such files next to the
# executable or in the source tree; a page cannot read the server's folders.)
function(mgfx_web_embed Target Source MountPoint)
  if(EMSCRIPTEN)
    target_link_options(${Target} PRIVATE
      "SHELL:--embed-file ${Source}@${MountPoint}"
      "--exclude-file=*.DS_Store")
    if(IS_DIRECTORY "${Source}")
      file(GLOB_RECURSE MGFX_WEB_EMBEDDED_FILES CONFIGURE_DEPENDS "${Source}/*")
    else()
      set(MGFX_WEB_EMBEDDED_FILES "${Source}")
    endif()
    set_property(TARGET ${Target} APPEND PROPERTY LINK_DEPENDS ${MGFX_WEB_EMBEDDED_FILES})
  endif()
endfunction()

# Dear ImGui library (optional)
if(MGFX_ENABLE_IMGUI)
  # Windows shared builds: ImGui must live in exactly one module, otherwise the
  # exe gets its own copy with a null GImGui. Build it as an OBJECT library so its
  # objects go into mgfx.dll only, and export the API via IMGUI_API.
  if(WIN32 AND NOT MGFX_STATIC)
    set(MGFX_IMGUI_LIB_TYPE OBJECT)
  else()
    set(MGFX_IMGUI_LIB_TYPE STATIC)
  endif()
  add_library(imgui ${MGFX_IMGUI_LIB_TYPE}
    modules/imgui/imgui.cpp
    modules/imgui/imgui_draw.cpp
    modules/imgui/imgui_tables.cpp
    modules/imgui/imgui_widgets.cpp
    modules/imgui/imgui_demo.cpp
    modules/imgui/backends/imgui_impl_sdl3.cpp
    modules/imgui/backends/imgui_impl_wgpu.cpp
  )
  target_include_directories(imgui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/imgui/backends
  )
  # WebGPU backend for ImGui: Skia's bundled Dawn
  target_compile_definitions(imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN)
  if(MGFX_STATIC)
    target_link_libraries(imgui PUBLIC SDL3::SDL3-static webgpu)
  else()
    target_link_libraries(imgui PUBLIC SDL3::SDL3 webgpu)
  endif()
  set_target_properties(imgui PROPERTIES CXX_STANDARD 17)
  if(WIN32 AND NOT MGFX_STATIC)
    target_compile_definitions(imgui
      PUBLIC IMGUI_USER_CONFIG="${CMAKE_CURRENT_SOURCE_DIR}/src/core/mgfx_imconfig.h"
      PRIVATE MGFX_EXPORTS)
  endif()
  if(APPLE)
    set_source_files_properties(
      modules/imgui/backends/imgui_impl_wgpu.cpp
      PROPERTIES COMPILE_FLAGS "-x objective-c++"
    )
  endif()
endif()

# MGFX library
set(MGFX_SOURCES
  src/audio/mgfx_beat_clock.cpp
  include/mgfx/mgfx_beat_clock.h
  src/core/mgfx_context.cpp
  src/core/mgfx_gamepad.cpp
  include/mgfx/mgfx_gamepad.h
  src/core/mgfx_motion.cpp
  src/core/mgfx_motion_backend.h
  include/mgfx/mgfx_motion.h
  src/core/mgfx_window.cpp
  src/dialogs/mgfx_popup_menu.cpp
  include/mgfx/mgfx.h
  include/mgfx/mgfx_types.h
  include/mgfx/mgfx_events.h
  include/mgfx/mgfx_window.h
  include/mgfx/mgfx_context.h
  include/mgfx/mgfx_dialogs.h
  include/mgfx/mgfx_dialogs_types.h
  include/mgfx/mgfx_popup_menu.h
  # Widget system
  include/mgfx/mgfx_rect.h
  include/mgfx/mgfx_widget.h
  src/widgets/mgfx_widget.cpp
  include/mgfx/mgfx_widget_context.h
  src/widgets/mgfx_widget_context.cpp
  include/mgfx/mgfx_param.h
  include/mgfx/mgfx_controls.h
  src/widgets/mgfx_controls.cpp
  include/mgfx/mgfx_controls_vector.h
  src/widgets/mgfx_controls_vector.cpp
  include/mgfx/mgfx_controls_bitmap.h
  src/widgets/mgfx_controls_bitmap.cpp
  include/mgfx/mgfx_controls_meters.h
  src/widgets/mgfx_controls_meters.cpp
  include/mgfx/mgfx_controls_text.h
  src/widgets/mgfx_controls_text.cpp
  include/mgfx/mgfx_controls_specialty.h
  src/widgets/mgfx_controls_specialty.cpp
  include/mgfx/mgfx_controls_svg.h
  src/widgets/mgfx_controls_svg.cpp
  include/mgfx/mgfx_anim.h
  include/mgfx/mgfx_sender.h
  include/mgfx/mgfx_window_function.h
  include/mgfx/mgfx_spectral_history.h
  # Node editor
  include/mgfx/mgfx_node_graph.h
  src/nodes/mgfx_node_graph.cpp
  include/mgfx/mgfx_node_canvas.h
  src/nodes/mgfx_node_canvas.cpp
  include/mgfx/mgfx_node_registry.h
  src/nodes/mgfx_node_registry.cpp
  include/mgfx/mgfx_node_editor.h
)

# Unified Skia backend abstraction (always included when using GPU rendering)
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_skia.h
  src/graphics/mgfx_skia.cpp
)

# Graphite backend (Graphite/Dawn)
list(APPEND MGFX_SOURCES
  src/graphics/mgfx_skia_graphite.h
  src/graphics/mgfx_skia_graphite.cpp
  include/mgfx/mgfx_graphite.h
  src/graphics/mgfx_graphite.cpp
  include/mgfx/mgfx_canvas.h
  src/canvas/mgfx_canvas.cpp
  src/canvas/mgfx_path.cpp
  include/mgfx/mgfx_resources.h
  src/resources/mgfx_resources.cpp
  src/resources/mgfx_resources_bundle.h
  include/mgfx/mgfx_framecapture.h
  src/media/mgfx_framecapture.cpp
)

# macOS/iOS bundle resource support (for GPU builds)
if(APPLE)
  list(APPEND MGFX_SOURCES src/resources/mgfx_resources_mac.mm)
endif()

# macOS-only platform cursor support (iOS/visionOS have no cursor)
if(APPLE AND NOT IOS AND NOT VISIONOS)
  list(APPEND MGFX_SOURCES src/core/mgfx_window_mac.mm src/core/mgfx_motion_mac.cpp)
  set_source_files_properties(src/core/mgfx_window_mac.mm src/dialogs/mgfx_dialogs_mac.mm
    src/webview/mgfx_webview_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()

# macOS modal timer for rendering during menu tracking
if(APPLE)
  list(APPEND MGFX_SOURCES src/core/mgfx_modal_timer_mac.mm)
  set_source_files_properties(src/core/mgfx_modal_timer_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()

# SVG support (optional, requires libsvg.a from Skia GPU build)
if(MGFX_ENABLE_SVG)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_svg.h
    src/canvas/mgfx_svg.cpp
  )
endif()

# SkParagraph rich text support (optional)
if(MGFX_ENABLE_SKPARAGRAPH)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_paragraph.h
    src/text/mgfx_paragraph.cpp
  )
endif()

# Markdown rendering support (optional, requires SkParagraph and cmark)
if(MGFX_ENABLE_MARKDOWN AND MGFX_ENABLE_SKPARAGRAPH)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_markdown.h
    src/text/mgfx_markdown.cpp
  )
endif()

# Bloom post-processing effect (pure WebGPU, no Skia dependency)
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_bloom.h
  src/graphics/mgfx_bloom.cpp
)

# Post-processing pipeline and effects (requires WebGPU)
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_postprocess.h
  src/graphics/mgfx_postprocess.cpp
  include/mgfx/mgfx_postprocess_effects.h
  src/graphics/mgfx_postprocess_effects.cpp
)

# Runtime shader support (SkSL)
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_shader.h
  src/graphics/mgfx_shader.cpp
)

# Font enumeration support
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_fonts.h
  src/text/mgfx_fonts.cpp
)

# Text editor support (based on Skia's skplaintexteditor)
list(APPEND MGFX_SOURCES
  src/texteditor/editor.h
  src/texteditor/editor.cpp
  src/texteditor/stringslice.h
  src/texteditor/stringslice.cpp
  src/texteditor/stringview.h
  src/texteditor/shape.h
  src/texteditor/shape.cpp
  src/texteditor/word_boundaries.h
  src/texteditor/word_boundaries.cpp
  include/mgfx/mgfx_textinput.h
  src/text/mgfx_textinput.cpp
)
# Enable ICU for word boundary detection (uses Skia's bundled ICU). The web
# Skia uses libgrapheme instead, selected by the defines in its metadata.
if(NOT EMSCRIPTEN)
  set_source_files_properties(src/texteditor/word_boundaries.cpp
    PROPERTIES COMPILE_DEFINITIONS "SK_UNICODE_ICU_IMPLEMENTATION")
endif()

# WebGPU 3D rendering and Skia integration
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_offscreen3d.h
  src/graphics/mgfx_offscreen3d.cpp
  include/mgfx/mgfx_gaussian_splat.h
  src/graphics/mgfx_gaussian_splat_internal.h
  src/graphics/mgfx_gaussian_splat.cpp
  src/graphics/mgfx_gaussian_splat_sort.h
  src/graphics/mgfx_gaussian_splat_sort.cpp
  src/graphics/mgfx_gaussian_splat_data.cpp
)

# IOSurface bridge — Apple-only, lets a third-party renderer
# write into a CVPixelBuffer/IOSurface that MGFX/Skia/Dawn samples without copies.
if(APPLE)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_iosurface_texture.h
    src/graphics/mgfx_iosurface_texture.mm
  )
  set_source_files_properties(src/graphics/mgfx_iosurface_texture.mm PROPERTIES
      COMPILE_FLAGS "-fobjc-arc")
endif()

# Waveform editor
list(APPEND MGFX_SOURCES
  include/mgfx/mgfx_waveform.h
  src/waveform/mgfx_waveform.cpp
  include/mgfx/mgfx_waveform_data.h
  src/waveform/mgfx_waveform_cache.h
  src/waveform/mgfx_waveform_cache.cpp
  src/waveform/mgfx_waveform_render.h
  src/waveform/mgfx_waveform_render.cpp
  src/waveform/mgfx_waveform_shaders.h
)

# JavaScript support
if(MGFX_ENABLE_JS)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_js.h
    src/js/mgfx_js_internal.h
    src/js/mgfx_js_runtime.cpp
    src/js/mgfx_js_canvas.cpp
    src/js/mgfx_js_window.cpp
    src/js/mgfx_js_events.cpp
    src/js/mgfx_js_audio.cpp
    src/js/mgfx_js_resources.cpp
    src/js/mgfx_js_gamepad.cpp
    src/js/mgfx_js_clock.cpp
    src/js/mgfx_js_fetch.cpp
    src/js/mgfx_js_fetch.h
    src/js/mgfx_js_webgpu.h
    src/js/mgfx_js_webgpu.cpp
  )
endif()

# Camera capture support (optional, uses SDL3 camera API)
if(MGFX_ENABLE_CAMERA)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_camera.h
    src/media/mgfx_camera.cpp
  )
endif()

# Audio data bridge (available for any audio visualization, JS bindings conditional)
if(MGFX_ENABLE_SFX OR MGFX_ENABLE_PLAYER OR MGFX_ENABLE_JS)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_audio.h
    src/audio/mgfx_audio.cpp
  )
endif()

# Audio decode support shared by SFX, Player and native Web Audio
if(MGFX_ENABLE_SFX OR MGFX_ENABLE_PLAYER OR (MGFX_ENABLE_JS AND MGFX_ENABLE_LABSOUND AND NOT EMSCRIPTEN))
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_audio_decode.h
    src/audio/mgfx_audio_decode.cpp
  )
endif()

# Sound effects support (optional, uses SDL3 audio API)
if(MGFX_ENABLE_SFX)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_sfx.h
    src/audio/mgfx_sfx.cpp
  )
endif()

# Audio player with transport controls (optional, uses SDL3 audio API)
if(MGFX_ENABLE_PLAYER)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_player.h
    src/audio/mgfx_player.cpp
  )
endif()

# Perfetto tracing support (optional)
if(MGFX_ENABLE_TRACING)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_trace.h
    src/core/mgfx_trace.cpp
  )
endif()

# WebView support (optional)
if(MGFX_ENABLE_WEBVIEW)
  if(APPLE AND NOT IOS AND NOT VISIONOS)
    list(APPEND MGFX_SOURCES
      include/mgfx/mgfx_webview.h
      src/webview/mgfx_webview.cpp
      include/mgfx/mgfx_subview.h
      src/webview/mgfx_subview.cpp
      include/mgfx/mgfx_webview_subview.h
      src/webview/mgfx_webview_subview.cpp
      src/webview/mgfx_webview_mac.h
      src/webview/mgfx_webview_mac.mm
    )
  elseif(WIN32)
    FetchContent_Declare(webview2
      URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.2903.40/microsoft.web.webview2.1.0.2903.40.nupkg
      URL_HASH SHA256=ef128016dd1e51c59178c827ed5b8aa3322c57afa8675d930f8109505542ad74
      DOWNLOAD_NAME webview2.zip
    )
    FetchContent_MakeAvailable(webview2)
    list(APPEND MGFX_SOURCES
      include/mgfx/mgfx_webview.h
      src/webview/mgfx_webview.cpp
      include/mgfx/mgfx_subview.h
      src/webview/mgfx_subview.cpp
      include/mgfx/mgfx_webview_subview.h
      src/webview/mgfx_webview_subview.cpp
      src/webview/mgfx_webview_win.h
      src/webview/mgfx_webview_win.cpp
    )
  elseif(UNIX AND NOT ANDROID AND NOT EMSCRIPTEN)
    # WebKitGTK, rendered offscreen and drawn by MGFX (see mgfx_webview_linux.h)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
      pkg_check_modules(MGFX_WEBKITGTK IMPORTED_TARGET webkit2gtk-4.1 gtk+-3.0)
    endif()
    if(MGFX_WEBKITGTK_FOUND)
      set(MGFX_WEBVIEW_LINUX ON)
      list(APPEND MGFX_SOURCES
        include/mgfx/mgfx_webview.h
        src/webview/mgfx_webview.cpp
        include/mgfx/mgfx_subview.h
        src/webview/mgfx_subview.cpp
        include/mgfx/mgfx_webview_subview.h
        src/webview/mgfx_webview_subview.cpp
        src/webview/mgfx_webview_linux.h
        src/webview/mgfx_webview_linux.cpp
      )
    else()
      message(STATUS "WebView: webkit2gtk-4.1 not found, building without WebView support")
    endif()
  endif()
endif()

# Platform-specific dialog implementations
if(APPLE)
  if(IOS OR VISIONOS)
    list(APPEND MGFX_SOURCES src/dialogs/mgfx_dialogs_ios.mm)
  else()
    list(APPEND MGFX_SOURCES src/dialogs/mgfx_dialogs_mac.mm)
  endif()
elseif(WIN32)
  list(APPEND MGFX_SOURCES src/dialogs/mgfx_dialogs_win.cpp src/dialogs/mgfx_utf8_win.h)
elseif(UNIX)
  list(APPEND MGFX_SOURCES src/dialogs/mgfx_dialogs_linux.cpp src/dialogs/mgfx_dialogs_linux.h src/dialogs/mgfx_dialogs_linux_ui.cpp)
endif()

# Build type: shared by default for faster iteration, static for distribution
if(MGFX_STATIC)
  add_library(mgfx STATIC ${MGFX_SOURCES})
else()
  add_library(mgfx SHARED ${MGFX_SOURCES})
  # Enable symbol visibility for shared library
  set_target_properties(mgfx PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
  )
  target_compile_definitions(mgfx PRIVATE MGFX_EXPORTS)
  if(WIN32)
    target_compile_definitions(mgfx PUBLIC MGFX_DLL)
  endif()
endif()

# Skia's ICU-based SkUnicode (SkParagraph, text shaping) loads icudtl.dat from
# the executable's directory on Windows; without it SkParagraph aborts.
if(WIN32 AND EXISTS "${SKIA_SOURCE_DIR}/share/icudtl.dat")
  configure_file("${SKIA_SOURCE_DIR}/share/icudtl.dat" "${CMAKE_BINARY_DIR}/icudtl.dat" COPYONLY)
endif()
include(GNUInstallDirs)
target_include_directories(mgfx
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    # Keep short includes such as "mgfx_context.h" working for existing consumers.
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/mgfx>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/mgfx>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/texteditor
)
target_compile_features(mgfx PUBLIC cxx_std_20)

if(MGFX_ENABLE_LINK)
  include(cmake/AbletonLink.cmake)
  mgfx_enable_link()
endif()

if(MGFX_ENABLE_MIDI)
  include(cmake/Midi.cmake)
  mgfx_enable_midi()
endif()

# ANGLE must precede Skia's opengl32 dependency on Windows. Otherwise
# static consumers resolve common GLES calls such as glReadPixels to desktop GL.
if(MGFX_ENABLE_JS)
  include(cmake/WebGL.cmake)
endif()

# Base libraries
if (MGFX_STATIC)
  target_link_libraries(mgfx PUBLIC SDL3::SDL3-static skia::skia)
else()
  target_link_libraries(mgfx PUBLIC SDL3::SDL3 skia::skia)
  if(APPLE OR WIN32)
    # @executable_path / the DLL search path can prefer a stale example copy.
    # Keep the runtime with the embedding helpers next to the shared library.
    target_copy_sdl3_binaries(mgfx)
  endif()
endif()

# WebGPU libraries (Graphite/Dawn)
target_link_libraries(mgfx PUBLIC sdl3webgpu webgpu)

# Web: everything that links mgfx also gets the JS that has a WebGPU device
# ready before the module runs (see tools/wasm/mgfx_pre.js).
if(EMSCRIPTEN)
  set(MGFX_WEB_PRE_JS "${CMAKE_CURRENT_SOURCE_DIR}/tools/wasm/mgfx_pre.js")
  target_link_options(mgfx PUBLIC "SHELL:--pre-js ${MGFX_WEB_PRE_JS}")
  # Emscripten's default stack is 64 KB, and in an optimized build overflowing
  # it silently overwrites static data. Programs written for the native
  # platforms expect a main-thread stack of 1 MB (Windows) or more.
  target_link_options(mgfx PUBLIC -sSTACK_SIZE=1048576)
  set_property(TARGET mgfx APPEND PROPERTY INTERFACE_LINK_DEPENDS "${MGFX_WEB_PRE_JS}")

  # A page has no system fonts: these are embedded in the module's filesystem
  # under /mgfx/fonts and become getFontManager()'s families. The first one,
  # by file name, is the default family.
  set(MGFX_WEB_FONTS
      "${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/Roboto/Roboto-Regular.ttf"
      "${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/Roboto/Roboto-Bold.ttf"
      CACHE STRING "Font files embedded as the default fonts of web builds")
  # These are embedded under /mgfx/fonts/fallback. They are families too, but
  # never the default one: text layout looks in them for a character that the
  # font in use lacks. The default faces have few symbols, so this one is the
  # symbol blocks of DejaVu Sans: arrows, shapes, box drawing, dingbats and
  # mathematical operators (tools/wasm/fonts/make_symbol_font.py makes it). It has
  # no emoji.
  set(MGFX_WEB_FALLBACK_FONTS
      "${CMAKE_CURRENT_SOURCE_DIR}/tools/wasm/fonts/DejaVuSans-Symbols.ttf"
      CACHE STRING "Font files embedded in web builds for the characters that the font in use lacks")
  function(mgfx_embed_web_fonts directory)
    foreach(font ${ARGN})
      get_filename_component(name "${font}" NAME)
      target_link_options(mgfx PUBLIC "SHELL:--embed-file ${font}@${directory}/${name}")
      set_property(TARGET mgfx APPEND PROPERTY INTERFACE_LINK_DEPENDS "${font}")
    endforeach()
  endfunction()
  # These are embedded under /mgfx/fonts/emoji. Text layout looks in them
  # first for a character that is an emoji by default, and last for any
  # other. Noto Emoji draws emoji in the colour of the text: it is 880 KB,
  # where a font of colour emoji is several megabytes.
  set(MGFX_WEB_EMOJI_FONTS
      "${CMAKE_CURRENT_SOURCE_DIR}/tools/wasm/fonts/NotoEmoji-Regular.ttf"
      CACHE STRING "Emoji font files embedded in web builds")
  mgfx_embed_web_fonts(/mgfx/fonts ${MGFX_WEB_FONTS})
  mgfx_embed_web_fonts(/mgfx/fonts/fallback ${MGFX_WEB_FALLBACK_FONTS})
  mgfx_embed_web_fonts(/mgfx/fonts/emoji ${MGFX_WEB_EMOJI_FONTS})
  # The web font manager is a subclass of SkFontMgr, and Skia has no RTTI
  set_source_files_properties(src/text/mgfx_fonts.cpp PROPERTIES COMPILE_OPTIONS -fno-rtti)
endif()

# Apple frameworks needed by mgfx_iosurface_texture.mm (CVPixelBuffer, IOSurface)
if(APPLE)
  target_link_libraries(mgfx PRIVATE
    "-framework CoreVideo"
    "-framework IOSurface"
  )
endif()

if(MGFX_ENABLE_IMGUI)
  target_link_libraries(mgfx PUBLIC imgui)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_IMGUI)
endif()

# Always defined: MGFX itself no longer checks it, but apps built on it may
target_compile_definitions(mgfx PUBLIC MGFX_HAS_GRAPHITE)

if(MGFX_ENABLE_SVG)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_SVG)
endif()
if(MGFX_ENABLE_SKPARAGRAPH)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_SKPARAGRAPH)
endif()
if(MGFX_ENABLE_MARKDOWN AND MGFX_ENABLE_SKPARAGRAPH)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_MARKDOWN)
  target_link_libraries(mgfx PRIVATE cmark::cmark)
endif()
if(MGFX_ENABLE_JS)
  target_link_libraries(mgfx PRIVATE jsengine)
  if(MGFX_ENABLE_LABSOUND AND NOT EMSCRIPTEN)
    include(cmake/FetchLabSound.cmake)
    mgfx_add_labsound()
    target_sources(mgfx PRIVATE src/js/mgfx_js_webaudio.cpp)
    target_link_libraries(mgfx PRIVATE LabSoundResonance LabSound)
    target_compile_definitions(mgfx PRIVATE MGFX_HAS_LABSOUND)
  elseif(EMSCRIPTEN)
    target_sources(mgfx PRIVATE src/js/mgfx_js_webaudio_web.cpp)  # the browser's Web Audio
  endif()
  if(WIN32)
    target_link_libraries(mgfx PRIVATE winhttp)
  elseif(NOT EMSCRIPTEN)
    find_package(CURL QUIET)
    if(CURL_FOUND)
      target_link_libraries(mgfx PRIVATE CURL::libcurl)
      target_compile_definitions(mgfx PRIVATE MGFX_FETCH_CURL)
    endif()
  endif()
  target_include_directories(mgfx PRIVATE ${CHOC_INCLUDE_DIR})  # For JSON parsing
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_JS)
  # FileWatcher (choc::file::Watcher): FSEvents on macOS, inotify on Linux
  if((APPLE AND NOT IOS AND NOT VISIONOS) OR (UNIX AND NOT APPLE AND NOT ANDROID AND NOT EMSCRIPTEN))
    target_compile_definitions(mgfx PRIVATE MGFX_HAS_FILE_WATCHER)
  endif()
endif()
if(MGFX_ENABLE_VIDEO)
  if(EMSCRIPTEN OR ANDROID)
    message(FATAL_ERROR "MGFX_ENABLE_VIDEO requires desktop or iOS")
  endif()
  if(MGFX_VIDEO_BACKEND STREQUAL "avfoundation")
    if(NOT APPLE)
      message(FATAL_ERROR "MGFX_VIDEO_BACKEND=avfoundation is only available on Apple platforms")
    endif()
    target_sources(mgfx PRIVATE src/media/mgfx_video_avfoundation.mm include/mgfx/mgfx_video.h)
    set_source_files_properties(src/media/mgfx_video_avfoundation.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(mgfx PRIVATE "-framework AVFoundation" "-framework CoreMedia")
  elseif(MGFX_VIDEO_BACKEND STREQUAL "mpv")
    if(IOS OR VISIONOS)
      message(FATAL_ERROR "MGFX_VIDEO_BACKEND=mpv is desktop-only; use avfoundation on iOS")
    endif()
    find_path(MPV_INCLUDE_DIR mpv/render.h HINTS ENV MPV_ROOT PATH_SUFFIXES include REQUIRED)
    find_library(MPV_LIBRARY NAMES mpv libmpv mpv-2 libmpv-2 libmpv.dll.a
                 HINTS ENV MPV_ROOT PATH_SUFFIXES lib REQUIRED)
    target_sources(mgfx PRIVATE src/media/mgfx_video_mpv.cpp include/mgfx/mgfx_video.h)
    target_include_directories(mgfx SYSTEM PRIVATE "${MPV_INCLUDE_DIR}")
    target_link_libraries(mgfx PRIVATE "${MPV_LIBRARY}")
  else()
    message(FATAL_ERROR "Unknown MGFX_VIDEO_BACKEND '${MGFX_VIDEO_BACKEND}' (use avfoundation or mpv)")
  endif()
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_VIDEO)
endif()

if(MGFX_ENABLE_CAMERA)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_CAMERA)
endif()
if(MGFX_ENABLE_SFX)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_SFX)
endif()
if(MGFX_ENABLE_SFX OR MGFX_ENABLE_PLAYER OR (MGFX_ENABLE_JS AND MGFX_ENABLE_LABSOUND AND NOT EMSCRIPTEN))
  target_include_directories(mgfx PRIVATE ${CHOC_INCLUDE_DIR})  # Audio decoders (MP3, OGG, FLAC)
endif()
if(MGFX_ENABLE_TRACING)
  target_compile_definitions(mgfx PUBLIC MGFX_ENABLE_TRACING)
  target_link_libraries(mgfx PUBLIC perfetto)
endif()
if(MGFX_ENABLE_RTSAN)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_RTSAN)
  rtsan_libs_enable(TARGET mgfx)
  # Re-export RTSan include dir and library so example executables can use them
  target_include_directories(mgfx PUBLIC "${CMAKE_BINARY_DIR}/_rtsan/include")
  target_link_libraries(mgfx PUBLIC RTSan::Standalone)
endif()
if(MGFX_ENABLE_WEBVIEW AND WIN32)
  if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64" OR CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|aarch64)$")
    set(webview2_arch arm64)
  elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(webview2_arch x64)
  else()
    set(webview2_arch x86)
  endif()
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_WEBVIEW)
  target_include_directories(mgfx SYSTEM PRIVATE "${webview2_SOURCE_DIR}/build/native/include" ${CHOC_INCLUDE_DIR})
  target_link_libraries(mgfx PRIVATE "${webview2_SOURCE_DIR}/build/native/${webview2_arch}/WebView2LoaderStatic.lib" ole32 shell32 shlwapi version)
elseif(MGFX_ENABLE_WEBVIEW AND APPLE AND NOT IOS AND NOT VISIONOS)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_WEBVIEW)
  target_link_libraries(mgfx PRIVATE "-framework WebKit")
endif()
if(MGFX_WEBVIEW_LINUX)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_WEBVIEW)
  target_link_libraries(mgfx PRIVATE PkgConfig::MGFX_WEBKITGTK)
endif()

# Platform-specific dialog linking
if(WIN32)
  target_link_libraries(mgfx PRIVATE comdlg32 ole32 shell32 wininet)
elseif(APPLE)
  target_link_libraries(mgfx PRIVATE "-framework UniformTypeIdentifiers")
  if(IOS OR VISIONOS)
    target_link_libraries(mgfx PRIVATE "-framework UIKit")
  else()
    # CoreAudio: HAL pre-warm during startup (see prewarmCoreAudio in mgfx_context.cpp)
    # IOKit: the motion sensor (mgfx_motion_mac.cpp)
    target_link_libraries(mgfx PRIVATE "-framework AppKit" "-framework CoreAudio" "-framework IOKit")
  endif()
elseif(UNIX)
  # Linux: fontconfig for system font discovery
  find_package(Fontconfig)
  if(Fontconfig_FOUND)
    target_link_libraries(mgfx PRIVATE Fontconfig::Fontconfig)
  endif()
  # Linux: dl for dynamic loading (GTK for dialogs)
  target_link_libraries(mgfx PRIVATE ${CMAKE_DL_LIBS})
endif()

# C++20 enables std::format, concepts, std::span, and other modern features
set_target_properties(mgfx PROPERTIES CXX_STANDARD 20)

# =============================================================================
# Install rules for XCFramework/package distribution
# =============================================================================
if(MGFX_ANGLE_DLLS)
  install(FILES ${MGFX_ANGLE_DLLS} DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

# Install the mgfx library (no EXPORT - we're building for XCFramework, not CMake packages)
install(TARGETS mgfx
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Export the public feature switches for each XCFramework slice. Some of these
# affect struct layout, and some public headers test them before any includes.
if(APPLE AND MGFX_STATIC)
  get_target_property(mgfx_features mgfx INTERFACE_COMPILE_DEFINITIONS)
  list(FILTER mgfx_features INCLUDE REGEX "^MGFX_(HAS|ENABLE)_[A-Z0-9_]+$")
  set(feature_header "#pragma once\n")
  foreach(feature IN LISTS mgfx_features)
    string(APPEND feature_header "#define ${feature} 1\n")
  endforeach()
  if(NOT MGFX_ENABLE_IMGUI)
    string(APPEND feature_header "#ifdef MGFX_HAS_IMGUI\n#error This MGFX slice excludes ImGui\n#endif\n")
  endif()
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mgfx_features.h" CONTENT "${feature_header}")
endif()

# Core public headers (always installed)
set(MGFX_PUBLIC_HEADERS
    include/mgfx/mgfx.h
    include/mgfx/mgfx_log.h
    include/mgfx/mgfx_theme.h
    include/mgfx/mgfx_trace.h
    include/mgfx/mgfx_rtsan.h
    include/mgfx/mgfx_types.h
    include/mgfx/mgfx_events.h
    include/mgfx/mgfx_context.h
    include/mgfx/mgfx_gamepad.h
    include/mgfx/mgfx_motion.h
    include/mgfx/mgfx_midi.h
    include/mgfx/mgfx_beat_clock.h
    include/mgfx/mgfx_sender_queue.h
    include/mgfx/mgfx_window.h
    include/mgfx/mgfx_dialogs.h
    include/mgfx/mgfx_dialogs_types.h
    include/mgfx/mgfx_popup_menu.h
)

# Graphite-dependent headers
list(APPEND MGFX_PUBLIC_HEADERS
    include/mgfx/mgfx_graphite.h
    include/mgfx/mgfx_skia.h
    include/mgfx/mgfx_postprocess.h
    include/mgfx/mgfx_postprocess_effects.h
    include/mgfx/mgfx_canvas.h
    include/mgfx/mgfx_shader.h
    include/mgfx/mgfx_fonts.h
    include/mgfx/mgfx_textinput.h
    include/mgfx/mgfx_offscreen3d.h
    include/mgfx/mgfx_gaussian_splat.h
    include/mgfx/mgfx_resources.h
    include/mgfx/mgfx_bloom.h
    include/mgfx/mgfx_framecapture.h
    include/mgfx/mgfx_waveform.h
    include/mgfx/mgfx_waveform_data.h
)
if(MGFX_ENABLE_SVG)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_svg.h include/mgfx/mgfx_controls_svg.h)
endif()
if(MGFX_ENABLE_SKPARAGRAPH)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_paragraph.h)
    if(MGFX_ENABLE_MARKDOWN)
        list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_markdown.h)
    endif()
endif()
if(APPLE)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_iosurface_texture.h)
endif()

# Optional module headers
if(MGFX_ENABLE_JS)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_js.h)
endif()
if(MGFX_ENABLE_VIDEO)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_video.h)
endif()
if(MGFX_ENABLE_CAMERA)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_camera.h)
endif()
if(MGFX_ENABLE_SFX)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_sfx.h)
endif()
if(MGFX_ENABLE_PLAYER)
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_player.h)
endif()
if(MGFX_ENABLE_SFX OR MGFX_ENABLE_PLAYER OR (MGFX_ENABLE_JS AND MGFX_ENABLE_LABSOUND AND NOT EMSCRIPTEN))
    list(APPEND MGFX_PUBLIC_HEADERS include/mgfx/mgfx_audio_decode.h)
endif()
if(MGFX_ENABLE_WEBVIEW)
    list(APPEND MGFX_PUBLIC_HEADERS
        include/mgfx/mgfx_webview.h
        include/mgfx/mgfx_subview.h
        include/mgfx/mgfx_webview_subview.h
    )
endif()
# Widget system headers
list(APPEND MGFX_PUBLIC_HEADERS
    include/mgfx/mgfx_widget.h
    include/mgfx/mgfx_controls_meters.h
    include/mgfx/mgfx_controls_specialty.h
    include/mgfx/mgfx_controls_text.h
    include/mgfx/mgfx_node_canvas.h
    include/mgfx/mgfx_node_editor.h
    include/mgfx/mgfx_node_graph.h
    include/mgfx/mgfx_node_registry.h
    include/mgfx/mgfx_spectral_history.h
    include/mgfx/mgfx_widget_context.h
    include/mgfx/mgfx_controls.h
    include/mgfx/mgfx_controls_bitmap.h
    include/mgfx/mgfx_controls_vector.h
    include/mgfx/mgfx_param.h
    include/mgfx/mgfx_anim.h
    include/mgfx/mgfx_rect.h
    include/mgfx/mgfx_sender.h
    include/mgfx/mgfx_window_function.h
    include/mgfx/mgfx_audio.h
)

install(FILES ${MGFX_PUBLIC_HEADERS}
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mgfx
)

option(MGFX_BUILD_TESTS "Build native MGFX tests" OFF)
if(MGFX_BUILD_TESTS AND NOT EMSCRIPTEN AND NOT IOS)
  enable_testing()
  # A separate translation unit per installed header catches missing includes
  # that the umbrella header or a previous include would otherwise hide.
  set(mgfx_header_checks "${CMAKE_CURRENT_BINARY_DIR}/header-checks/legacy.cpp")
  file(GENERATE OUTPUT "${mgfx_header_checks}" CONTENT "#include <mgfx.h>\n")
  foreach(header IN LISTS MGFX_PUBLIC_HEADERS)
    get_filename_component(name "${header}" NAME)
    set(check "${CMAKE_CURRENT_BINARY_DIR}/header-checks/${name}.cpp")
    file(GENERATE OUTPUT "${check}" CONTENT "#include <mgfx/${name}>\n")
    list(APPEND mgfx_header_checks "${check}")
  endforeach()
  add_library(mgfx_header_checks OBJECT ${mgfx_header_checks})
  target_link_libraries(mgfx_header_checks PRIVATE mgfx)
  set_target_properties(mgfx_header_checks PROPERTIES UNITY_BUILD OFF)

  add_executable(node_state_test tests/node_state_test.cpp)
  target_link_libraries(node_state_test PRIVATE mgfx)
  target_compile_features(node_state_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(node_state_test)
  add_test(NAME node_state COMMAND node_state_test)
  foreach(test_name IN ITEMS window_lifecycle embedded_events render_concurrency waveform_rendering midi beat_clock motion gaussian_splat)
    add_executable(${test_name}_test tests/${test_name}_test.cpp)
    target_link_libraries(${test_name}_test PRIVATE mgfx)
    target_compile_features(${test_name}_test PRIVATE cxx_std_20)
    target_treat_all_warnings_as_errors(${test_name}_test)
    add_test(NAME ${test_name} COMMAND ${test_name}_test)
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 60)
  endforeach()
  if(WIN32)
    target_copy_sdl3_binaries(midi_test)
    target_copy_sdl3_binaries(beat_clock_test)
    target_copy_sdl3_binaries(gaussian_splat_test)
  endif()
  if(MGFX_ENABLE_SFX OR MGFX_ENABLE_PLAYER OR MGFX_ENABLE_JS)
    add_executable(audio_bridge_test tests/audio_bridge_test.cpp)
    target_link_libraries(audio_bridge_test PRIVATE mgfx)
    target_compile_features(audio_bridge_test PRIVATE cxx_std_20)
    target_treat_all_warnings_as_errors(audio_bridge_test)
    add_test(NAME audio_bridge COMMAND audio_bridge_test)
  endif()
  # Exercise the private cache implementation without exporting it from the DLL.
  add_executable(waveform_cache_test tests/waveform_cache_test.cpp src/waveform/mgfx_waveform_cache.cpp)
  target_include_directories(waveform_cache_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_link_libraries(waveform_cache_test PRIVATE mgfx)
  target_compile_features(waveform_cache_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(waveform_cache_test)
  add_test(NAME waveform_cache COMMAND waveform_cache_test)
  add_executable(spectral_history_test tests/spectral_history_test.cpp)
  target_link_libraries(spectral_history_test PRIVATE mgfx)
  target_compile_features(spectral_history_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(spectral_history_test)
  add_test(NAME spectral_history COMMAND spectral_history_test)
  if(MGFX_ENABLE_PLAYER)
    target_compile_definitions(render_concurrency_test PRIVATE MGFX_TEST_PLAYER)
  endif()
  add_executable(node_pan_test tests/node_pan_test.cpp)
  target_link_libraries(node_pan_test PRIVATE mgfx)
  target_compile_features(node_pan_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(node_pan_test)
  add_test(NAME node_pan COMMAND node_pan_test)
  add_executable(widget_rendering_test tests/widget_rendering_test.cpp)
  target_link_libraries(widget_rendering_test PRIVATE mgfx)
  target_compile_features(widget_rendering_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(widget_rendering_test)
  add_test(NAME widget_rendering COMMAND widget_rendering_test)
  # The dispatcher that the CLI and the browser runtime share
  add_executable(script_widget_input_test tests/script_widget_input_test.cpp)
  target_link_libraries(script_widget_input_test PRIVATE mgfx)
  target_compile_features(script_widget_input_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(script_widget_input_test)
  add_test(NAME script_widget_input COMMAND script_widget_input_test)
  if(MGFX_ENABLE_SVG)
    add_executable(svg_sizing_test tests/svg_sizing_test.cpp)
    target_link_libraries(svg_sizing_test PRIVATE mgfx)
    target_compile_features(svg_sizing_test PRIVATE cxx_std_20)
    target_treat_all_warnings_as_errors(svg_sizing_test)
    add_test(NAME svg_sizing COMMAND svg_sizing_test)
  endif()
  if(MGFX_ENABLE_SKPARAGRAPH)
    add_executable(canvas_font_test tests/canvas_font_test.cpp)
    target_link_libraries(canvas_font_test PRIVATE mgfx)
    target_compile_features(canvas_font_test PRIVATE cxx_std_20)
    target_compile_definitions(canvas_font_test PRIVATE
      MGFX_TEST_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/Roboto")
    target_treat_all_warnings_as_errors(canvas_font_test)
    add_test(NAME canvas_font COMMAND canvas_font_test)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(mgfx_cocoa_tests embedded_editors)
    if(MGFX_STATIC)
      # The mouse test replaces CGWarpMouseCursorPosition() at link time.
      list(APPEND mgfx_cocoa_tests embedded_mouse)
    endif()
    foreach(test_name IN LISTS mgfx_cocoa_tests)
      add_executable(${test_name}_test tests/${test_name}_test.mm)
      target_compile_options(${test_name}_test PRIVATE -fobjc-arc)
      target_link_libraries(${test_name}_test PRIVATE mgfx "-framework Cocoa")
      target_compile_features(${test_name}_test PRIVATE cxx_std_20)
      target_treat_all_warnings_as_errors(${test_name}_test)
      add_test(NAME ${test_name} COMMAND ${test_name}_test)
      set_tests_properties(${test_name} PROPERTIES TIMEOUT 60)
    endforeach()
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND MGFX_STATIC)
    foreach(plugin objc_plugin_a objc_plugin_b)
      add_library(${plugin} MODULE tests/objc_plugin.mm)
      target_link_libraries(${plugin} PRIVATE mgfx)
      # Also catch private classes in archive members the test doesn't call.
      target_link_options(${plugin} PRIVATE -ObjC)
      target_treat_all_warnings_as_errors(${plugin})
    endforeach()
    add_executable(objc_plugin_test tests/objc_plugin_test.mm)
    target_compile_options(objc_plugin_test PRIVATE -fobjc-arc)
    target_compile_features(objc_plugin_test PRIVATE cxx_std_20)
    target_link_libraries(objc_plugin_test PRIVATE "-framework Cocoa")
    target_treat_all_warnings_as_errors(objc_plugin_test)
    add_dependencies(objc_plugin_test objc_plugin_a objc_plugin_b)
    add_test(NAME objc_plugins COMMAND objc_plugin_test
      $<TARGET_FILE:objc_plugin_a> $<TARGET_FILE:objc_plugin_b>)
    set_tests_properties(objc_plugins PROPERTIES TIMEOUT 60
      FAIL_REGULAR_EXPRESSION "is implemented in both")
  endif()
endif()

# Video playback test. On iOS it is built for the simulator and run with
# `xcrun simctl spawn booted <build>/video_test` (see docs/video.md).
if(MGFX_BUILD_TESTS AND MGFX_ENABLE_VIDEO)
  if(MGFX_VIDEO_BACKEND STREQUAL "avfoundation")
    add_executable(video_test tests/video_test.cpp tests/video_test_movie_avfoundation.mm)
    set_source_files_properties(tests/video_test_movie_avfoundation.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(video_test PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
    target_compile_definitions(video_test PRIVATE MGFX_TEST_VIDEO_ROTATION)
  else()
    add_executable(video_test tests/video_test.cpp tests/video_test_movie_y4m.cpp)
  endif()
  target_link_libraries(video_test PRIVATE mgfx)
  target_compile_features(video_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(video_test)
  if(NOT IOS AND NOT VISIONOS)
    add_test(NAME video COMMAND video_test)
    set_tests_properties(video PROPERTIES TIMEOUT 60)
  endif()
endif()

if(MGFX_BUILD_SCREENSAVER OR (MGFX_BUILD_CLI AND CMAKE_SYSTEM_NAME STREQUAL "Darwin"))
  add_subdirectory(tools/cli/screensaver)
endif()

if(MGFX_BUILD_EXAMPLES OR MGFX_BUILD_CLI)

# Shared by the CLI and the examples (CLI args, screenshots, utilities)
add_library(example_common STATIC
    tools/common/example_app.cpp
    tools/common/example_app.h
    tools/common/skia_utils.h
)
target_include_directories(example_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tools/common)
target_link_libraries(example_common PUBLIC mgfx)
if(WIN32)
  # An INTERFACE source is compiled into every executable that links
  # example_common, so each example exe gets the icon (a resource in the
  # static library itself would be dropped by the linker).
  target_sources(example_common INTERFACE
      ${CMAKE_CURRENT_SOURCE_DIR}/tools/common/app_icon.rc)
endif()
if(EMSCRIPTEN)
  # The examples keep their state in main() and call Context::run(), which can
  # only block in a browser with JSPI (WebAssembly stack switching). Emscripten
  # still labels its JSPI support experimental.
  target_link_options(example_common PUBLIC -sJSPI -Wno-experimental)
endif()
set_target_properties(example_common PROPERTIES CXX_STANDARD 20)
endif()

if(MGFX_BUILD_CLI)
  include(cmake/Cli.cmake)
endif()

# MGFX browser runtime (Emscripten only): mgfx.js + mgfx.wasm, which run MGFX
# JavaScript UIs in a web page. Built into <build>/web together with a host
# page (tools/wasm/index.html) and a demo project (tools/wasm/stage_project.cmake):
#   python3 -m http.server -d build/web-release/web   # then open localhost:8000
if(EMSCRIPTEN AND MGFX_ENABLE_JS)
  add_executable(mgfx_web
      tools/wasm/mgfx_web.cpp
  )
  target_link_libraries(mgfx_web PRIVATE mgfx)
  set_target_properties(mgfx_web PROPERTIES CXX_STANDARD 20)

  # Note: NOT using -sEXPORT_ES6 so the module can be loaded via script tag
  target_link_options(mgfx_web PRIVATE
    -sALLOW_MEMORY_GROWTH=1
    -sMODULARIZE=1
    -sEXPORT_NAME=MgfxModule
    -sENVIRONMENT=web
    -lembind
  )

  # Output as .js (the .wasm is generated alongside)
  set(MGFX_WEB_OUTPUT_DIR "${CMAKE_BINARY_DIR}/web")
  configure_file(tools/wasm/favicon.svg ${MGFX_WEB_OUTPUT_DIR}/favicon.svg COPYONLY)
  configure_file(tools/wasm/index.html ${MGFX_WEB_OUTPUT_DIR}/index.html COPYONLY)
  set_target_properties(mgfx_web PROPERTIES
    SUFFIX ".js"
    OUTPUT_NAME "mgfx"
    RUNTIME_OUTPUT_DIRECTORY "${MGFX_WEB_OUTPUT_DIR}"
  )

  include(cmake/ResonanceAudioWeb.cmake)
  mgfx_add_resonance_audio_web("${MGFX_WEB_OUTPUT_DIR}")
  add_dependencies(mgfx_web mgfx_resonance_audio_web)

  # Stage the project again when the bundled sketches change
  file(GLOB_RECURSE MGFX_WEB_SKETCHES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/build/web-sketches/*.js")
  set_property(TARGET mgfx_web APPEND PROPERTY LINK_DEPENDS ${MGFX_WEB_SKETCHES})
  add_custom_command(TARGET mgfx_web POST_BUILD
    COMMAND ${CMAKE_COMMAND}
      -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
      -DOUTPUT_DIR=${MGFX_WEB_OUTPUT_DIR}
      -DHAS_CAMERA=${MGFX_ENABLE_CAMERA}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/wasm/stage_project.cmake
    COMMENT "Staging the browser runtime's demo project"
  )
endif()

# Last, as the examples use everything above
if(MGFX_HAS_EXAMPLES)
  add_subdirectory(examples)
endif()
