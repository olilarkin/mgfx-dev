cmake_minimum_required(VERSION 3.25)
project(mygraphics-examples VERSION 1.0.0 LANGUAGES C CXX)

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
option(SKIA_USE_GRAPHITE "Use Skia Graphite GPU backend with Dawn" ON)
option(MGFX_ENABLE_SVG "Enable SVG support (requires libsvg.a from Skia)" ON)
option(MGFX_ENABLE_SKPARAGRAPH "Enable SkParagraph rich text layout (requires SKIA_USE_GRAPHITE)" ON)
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
option(MGFX_BUILD_EXAMPLES "Build example applications" ON)
option(MGFX_BUILD_SCREENSAVER "Build the macOS or Windows JavaScript screen saver" OFF)
option(MGFX_BUILD_SWIFTUI_DEMO "Build the Apple SwiftUI glass app sketch" OFF)
option(MGFX_FETCH_SPONZA "Download the Sponza glTF scene (~53 MB) for the WebGPU and SwiftUI demos" ON)
option(MGFX_ENABLE_TRACING "Enable Perfetto tracing for performance profiling" OFF)
option(MGFX_ENABLE_WEBVIEW "Enable WebView support (WKWebView on macOS, WebView2 on Windows, WebKitGTK on Linux)" ON)
option(MGFX_ENABLE_RTSAN "Enable RealtimeSanitizer for audio thread safety checking" OFF)

if(MGFX_BUILD_SCREENSAVER OR (MGFX_BUILD_CLI AND CMAKE_SYSTEM_NAME STREQUAL "Darwin"))
  if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    enable_language(OBJCXX OBJC)
  elseif(NOT WIN32)
    message(FATAL_ERROR "MGFX_BUILD_SCREENSAVER requires macOS or Windows")
  endif()
  if(NOT MGFX_STATIC OR NOT MGFX_ENABLE_JS OR NOT SKIA_USE_GRAPHITE)
    message(FATAL_ERROR "The screen saver requires MGFX_STATIC, MGFX_ENABLE_JS and SKIA_USE_GRAPHITE")
  endif()
endif()

if(APPLE AND MGFX_BUILD_SWIFTUI_DEMO)
  enable_language(OBJCXX Swift)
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

# GLM math library (header-only)
add_subdirectory(modules/glm)

# Signalsmith Linear DSP library (header-only, with platform optimizations)
add_subdirectory(modules/signalsmith-linear)

# Helper function to configure Emscripten targets
function(configure_emscripten_target Target)
  if(EMSCRIPTEN)
    set_target_properties(${Target} PROPERTIES SUFFIX ".html")
    set_property(GLOBAL APPEND PROPERTY MGFX_WEB_EXAMPLES ${Target})
    # No Asyncify: wasm/mgfx_pre.js (linked in through the mgfx target) has the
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
if(SKIA_USE_GRAPHITE)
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
endif()

# macOS/iOS bundle resource support (for GPU builds)
if(SKIA_USE_GRAPHITE AND APPLE)
  list(APPEND MGFX_SOURCES src/resources/mgfx_resources_mac.mm)
endif()

# macOS-only platform cursor support (iOS/visionOS have no cursor)
if(APPLE AND NOT IOS AND NOT VISIONOS)
  list(APPEND MGFX_SOURCES src/core/mgfx_window_mac.mm)
  set_source_files_properties(src/core/mgfx_window_mac.mm src/dialogs/mgfx_dialogs_mac.mm
    src/webview/mgfx_webview_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()

# macOS modal timer for rendering during menu tracking
if(APPLE)
  list(APPEND MGFX_SOURCES src/core/mgfx_modal_timer_mac.mm)
  set_source_files_properties(src/core/mgfx_modal_timer_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()

# SVG support (optional, requires libsvg.a from Skia GPU build)
if(MGFX_ENABLE_SVG AND SKIA_USE_GRAPHITE)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_svg.h
    src/canvas/mgfx_svg.cpp
  )
endif()

# SkParagraph rich text support (optional)
if(MGFX_ENABLE_SKPARAGRAPH AND SKIA_USE_GRAPHITE)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_paragraph.h
    src/text/mgfx_paragraph.cpp
  )
endif()

# Markdown rendering support (optional, requires SkParagraph and cmark)
if(MGFX_ENABLE_MARKDOWN AND MGFX_ENABLE_SKPARAGRAPH AND SKIA_USE_GRAPHITE)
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
if(SKIA_USE_GRAPHITE)
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_postprocess.h
    src/graphics/mgfx_postprocess.cpp
    include/mgfx/mgfx_postprocess_effects.h
    src/graphics/mgfx_postprocess_effects.cpp
  )
endif()

# Runtime shader support (SkSL)
if(SKIA_USE_GRAPHITE)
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

  # Offscreen 3D to Skia integration
  list(APPEND MGFX_SOURCES
    include/mgfx/mgfx_offscreen3d.h
    src/graphics/mgfx_offscreen3d.cpp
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
endif()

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
  elseif(UNIX AND NOT ANDROID AND NOT EMSCRIPTEN AND SKIA_USE_GRAPHITE)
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
# ready before the module runs (see wasm/mgfx_pre.js).
if(EMSCRIPTEN)
  set(MGFX_WEB_PRE_JS "${CMAKE_CURRENT_SOURCE_DIR}/wasm/mgfx_pre.js")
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
  # mathematical operators (wasm/fonts/make_symbol_font.py makes it). It has
  # no emoji.
  set(MGFX_WEB_FALLBACK_FONTS
      "${CMAKE_CURRENT_SOURCE_DIR}/wasm/fonts/DejaVuSans-Symbols.ttf"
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
      "${CMAKE_CURRENT_SOURCE_DIR}/wasm/fonts/NotoEmoji-Regular.ttf"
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

# Skia backend compile definitions
if(SKIA_USE_GRAPHITE)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_GRAPHITE)
endif()

if(MGFX_ENABLE_SVG AND SKIA_USE_GRAPHITE)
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
    target_link_libraries(mgfx PRIVATE LabSound)
    target_compile_definitions(mgfx PRIVATE MGFX_HAS_LABSOUND)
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
  if(EMSCRIPTEN OR ANDROID OR NOT SKIA_USE_GRAPHITE)
    message(FATAL_ERROR "MGFX_ENABLE_VIDEO requires Skia Graphite on desktop or iOS")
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
    target_link_libraries(mgfx PRIVATE "-framework AppKit" "-framework CoreAudio")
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
    include/mgfx/mgfx_midi.h
    include/mgfx/mgfx_beat_clock.h
    include/mgfx/mgfx_sender_queue.h
    include/mgfx/mgfx_window.h
    include/mgfx/mgfx_dialogs.h
    include/mgfx/mgfx_dialogs_types.h
    include/mgfx/mgfx_popup_menu.h
)

# Graphite-dependent headers
if(SKIA_USE_GRAPHITE)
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
if(MGFX_BUILD_TESTS AND SKIA_USE_GRAPHITE AND NOT EMSCRIPTEN AND NOT IOS)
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

  foreach(test_name IN ITEMS window_lifecycle embedded_events render_concurrency waveform_rendering midi beat_clock)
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
  endif()
  # Exercise the private cache implementation without exporting it from the DLL.
  add_executable(waveform_cache_test tests/waveform_cache_test.cpp src/waveform/mgfx_waveform_cache.cpp)
  target_include_directories(waveform_cache_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_link_libraries(waveform_cache_test PRIVATE mgfx)
  target_compile_features(waveform_cache_test PRIVATE cxx_std_20)
  target_treat_all_warnings_as_errors(waveform_cache_test)
  add_test(NAME waveform_cache COMMAND waveform_cache_test)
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
# `xcrun simctl spawn booted <build>/video_test` (see Documentation/video.md).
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
  add_subdirectory(cli/screensaver)
endif()

# Native SwiftUI app; independently selectable from the SDL example executables.
if(APPLE AND MGFX_BUILD_SWIFTUI_DEMO)
  add_subdirectory(examples/swiftui_glass)
endif()

if(MGFX_BUILD_EXAMPLES OR MGFX_BUILD_CLI)

# Shared by the CLI and the examples (CLI args, screenshots, utilities)
add_library(example_common STATIC
    app/example_app.cpp
    app/example_app.h
    app/skia_utils.h
)
target_include_directories(example_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(example_common PUBLIC mgfx)
if(WIN32)
  # An INTERFACE source is compiled into every executable that links
  # example_common, so each example exe gets the icon (a resource in the
  # static library itself would be dropped by the linker).
  target_sources(example_common INTERFACE
      ${CMAKE_CURRENT_SOURCE_DIR}/app/app_icon.rc)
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

if(MGFX_BUILD_EXAMPLES)

# Triangle demo example
add_executable(triangle_demo
    examples/triangle/main.cpp
    examples/triangle/triangle_demo.cpp
    examples/triangle/triangle_demo.h
)
target_link_libraries(triangle_demo PRIVATE mgfx example_common)
set_target_properties(triangle_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(triangle_demo)
target_copy_webgpu_binaries(triangle_demo)
target_copy_sdl3_binaries(triangle_demo)
target_copy_mgfx_binaries(triangle_demo)
configure_emscripten_target(triangle_demo)

# GPU particle shape morphing with compute shaders and bloom
add_executable(particle_shapes_demo
    examples/particles/main.cpp
)
target_link_libraries(particle_shapes_demo PRIVATE mgfx example_common glm::glm)
if(WIN32)
  target_link_libraries(particle_shapes_demo PRIVATE ws2_32)  # MCP HTTP server sockets
endif()
if(MGFX_ENABLE_JS)
  target_link_libraries(particle_shapes_demo PRIVATE jsengine)
endif()
set_target_properties(particle_shapes_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(particle_shapes_demo)
target_copy_webgpu_binaries(particle_shapes_demo)
target_copy_sdl3_binaries(particle_shapes_demo)
target_copy_mgfx_binaries(particle_shapes_demo)
configure_emscripten_target(particle_shapes_demo)

# Copy web content for editor panel
if(MGFX_ENABLE_WEBVIEW)
  add_custom_command(TARGET particle_shapes_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/examples/particles/web
      $<TARGET_FILE_DIR:particle_shapes_demo>/particles_web
    COMMENT "Copying particle shapes web content"
  )
endif()
# Skia demo example
add_executable(skia_demo
    examples/skia/main.cpp
    examples/skia/skia_demo.cpp
    examples/skia/skia_demo.h
)
target_link_libraries(skia_demo PRIVATE mgfx example_common)
set_target_properties(skia_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(skia_demo)
target_copy_webgpu_binaries(skia_demo)
target_copy_sdl3_binaries(skia_demo)
target_copy_mgfx_binaries(skia_demo)
configure_emscripten_target(skia_demo)

# Preset Interpolator demo (int.lib style preset interpolation)
add_executable(preset_interpolator
    examples/preset_interpolator/main.cpp
    examples/preset_interpolator/preset_interpolator.cpp
    examples/preset_interpolator/preset_interpolator.h
)
target_link_libraries(preset_interpolator PRIVATE mgfx example_common)
set_target_properties(preset_interpolator PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(preset_interpolator)
target_copy_webgpu_binaries(preset_interpolator)
target_copy_sdl3_binaries(preset_interpolator)
target_copy_mgfx_binaries(preset_interpolator)
configure_emscripten_target(preset_interpolator)

# Backdrop filters demo (SkImageFilters)
add_executable(backdrop_demo
    examples/backdrop_filters/main.cpp
    examples/backdrop_filters/backdrop_demo.cpp
    examples/backdrop_filters/backdrop_demo.h
)
target_link_libraries(backdrop_demo PRIVATE mgfx example_common)
set_target_properties(backdrop_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(backdrop_demo)
target_copy_webgpu_binaries(backdrop_demo)
target_copy_sdl3_binaries(backdrop_demo)
target_copy_mgfx_binaries(backdrop_demo)
configure_emscripten_target(backdrop_demo)

# Event viewer example
add_executable(event_viewer
    examples/event_viewer/main.cpp
    examples/event_viewer/event_viewer.cpp
    examples/event_viewer/event_viewer.h
)
target_link_libraries(event_viewer PRIVATE mgfx example_common)
set_target_properties(event_viewer PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(event_viewer)
target_copy_webgpu_binaries(event_viewer)
target_copy_sdl3_binaries(event_viewer)
target_copy_mgfx_binaries(event_viewer)
configure_emscripten_target(event_viewer)

# Gamepad demo (game controllers: input, rumble, LEDs, touchpad, motion)
if(SKIA_USE_GRAPHITE)
add_executable(gamepad_demo
    examples/gamepad/main.cpp
)
target_link_libraries(gamepad_demo PRIVATE mgfx example_common)
set_target_properties(gamepad_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(gamepad_demo)
target_copy_webgpu_binaries(gamepad_demo)
target_copy_sdl3_binaries(gamepad_demo)
target_copy_mgfx_binaries(gamepad_demo)
configure_emscripten_target(gamepad_demo)
endif()

# Dialogs test example
add_executable(dialogs_test
    examples/dialogs/main.cpp
    examples/dialogs/dialogs_test.cpp
    examples/dialogs/dialogs_test.h
)
target_link_libraries(dialogs_test PRIVATE mgfx example_common)
set_target_properties(dialogs_test PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(dialogs_test)
target_copy_webgpu_binaries(dialogs_test)
target_copy_sdl3_binaries(dialogs_test)
target_copy_mgfx_binaries(dialogs_test)
configure_emscripten_target(dialogs_test)

# Multi-window demo example
add_executable(multiwindow_demo
    examples/multiwindow/main.cpp
    examples/multiwindow/multiwindow_demo.cpp
    examples/multiwindow/multiwindow_demo.h
)
target_link_libraries(multiwindow_demo PRIVATE mgfx example_common)
set_target_properties(multiwindow_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(multiwindow_demo)
target_copy_webgpu_binaries(multiwindow_demo)
target_copy_sdl3_binaries(multiwindow_demo)
target_copy_mgfx_binaries(multiwindow_demo)
configure_emscripten_target(multiwindow_demo)

# Popup window demo (lightweight popup windows for menus)
if(SKIA_USE_GRAPHITE)
add_executable(popup_window_demo
    examples/popup_window/main.cpp
    examples/popup_window/popup_window_demo.cpp
    examples/popup_window/popup_window_demo.h
)
target_link_libraries(popup_window_demo PRIVATE mgfx example_common)
set_target_properties(popup_window_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(popup_window_demo)
target_copy_webgpu_binaries(popup_window_demo)
target_copy_sdl3_binaries(popup_window_demo)
target_copy_mgfx_binaries(popup_window_demo)
endif()

# Transparent window demo
add_executable(transparent_demo
    examples/transparent/main.cpp
)
target_link_libraries(transparent_demo PRIVATE mgfx example_common)
set_target_properties(transparent_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(transparent_demo)
target_copy_webgpu_binaries(transparent_demo)
target_copy_sdl3_binaries(transparent_demo)
target_copy_mgfx_binaries(transparent_demo)

# WebGPU Demo
add_executable(wgpu_demo
    examples/wgpu_demo/main.cpp
    examples/wgpu_demo/wgpu_demo.cpp
    examples/wgpu_demo/wgpu_demo.h
    examples/wgpu_demo/example.h
    examples/wgpu_demo/gpu_util.h
    examples/wgpu_demo/cgltf_impl.cpp
    examples/wgpu_demo/examples/clear_screen.h
    examples/wgpu_demo/examples/triangle.h
    examples/wgpu_demo/examples/spinning_cube.h
    examples/wgpu_demo/examples/textured_quad.h
    examples/wgpu_demo/examples/instancing.h
    examples/wgpu_demo/examples/gradient.h
    examples/wgpu_demo/examples/points.h
    examples/wgpu_demo/examples/lines.h
    examples/wgpu_demo/examples/blending.h
    examples/wgpu_demo/examples/depth_test.h
    examples/wgpu_demo/examples/game_of_life.h
    examples/wgpu_demo/examples/two_cubes.h
    examples/wgpu_demo/examples/wireframe.h
    examples/wgpu_demo/examples/compute_boids.h
    examples/wgpu_demo/examples/cubemap.h
    examples/wgpu_demo/examples/fractal_cube.h
    examples/wgpu_demo/examples/shadow_mapping.h
    examples/wgpu_demo/examples/stencil_mask.h
    examples/wgpu_demo/examples/bloom.h
    examples/wgpu_demo/examples/particle_bloom.h
    examples/wgpu_demo/examples/stack_blur.h
    examples/wgpu_demo/examples/gltf_model.h
    examples/wgpu_demo/examples/pristine_grid.h
    examples/wgpu_demo/examples/slug_text.h
    examples/wgpu_demo/examples/ink_fluid.h
    examples/wgpu_demo/examples/water_pool.h
    examples/wgpu_demo/examples/particle_liquid.h
    examples/wgpu_demo/examples/fft_ocean.h
)
target_include_directories(wgpu_demo PRIVATE
    ${CMAKE_SOURCE_DIR}/modules/cgltf
    ${CMAKE_SOURCE_DIR}/modules/stb
)
target_link_libraries(wgpu_demo PRIVATE mgfx example_common glm::glm)
set_target_properties(wgpu_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(wgpu_demo)
target_copy_webgpu_binaries(wgpu_demo)
target_copy_sdl3_binaries(wgpu_demo)
target_copy_mgfx_binaries(wgpu_demo)
configure_emscripten_target(wgpu_demo)

# Embed DamagedHelmet glTF model resources
mgfx_embed_resources(TARGET wgpu_demo
    BASE_DIR examples/wgpu_demo/resources
    RESOURCES
        DamagedHelmet/DamagedHelmet.gltf
        DamagedHelmet/DamagedHelmet.bin
        DamagedHelmet/Default_albedo.jpg
        DamagedHelmet/Default_metalRoughness.jpg
        DamagedHelmet/Default_normal.jpg
        DamagedHelmet/Default_AO.jpg
        DamagedHelmet/Default_emissive.jpg
        fonts/Roboto-Medium.ttf
)

# Sponza scene for the Deferred Rendering example (downloaded, not embedded - see FetchSponza.cmake)
if(MGFX_FETCH_SPONZA AND NOT EMSCRIPTEN AND NOT IOS)
  include(FetchSponza)
  mgfx_fetch_sponza(MGFX_SPONZA_GLTF)
  if(MGFX_SPONZA_GLTF)
    target_compile_definitions(wgpu_demo PRIVATE MGFX_SPONZA_GLTF_PATH="${MGFX_SPONZA_GLTF}")
  endif()
endif()

# Canvas 2D demo example
add_executable(canvas_demo
    examples/canvas/main.cpp
    examples/canvas/canvas_demo.cpp
    examples/canvas/canvas_demo.h
)
target_link_libraries(canvas_demo PRIVATE mgfx example_common)
set_target_properties(canvas_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(canvas_demo)
target_copy_webgpu_binaries(canvas_demo)
target_copy_sdl3_binaries(canvas_demo)
target_copy_mgfx_binaries(canvas_demo)
configure_emscripten_target(canvas_demo)

# Embed resources for distribution (also works alongside file loading)
# Includes both 1x and 2x variants for HiDPI support
mgfx_embed_resources(TARGET canvas_demo
    BASE_DIR examples/canvas/resources
    RESOURCES
        img/knob.png
        img/knob@2x.png
        img/knob-rotate.png
        img/knob-rotate@2x.png
        img/button.png
        img/button@2x.png
        img/slider-track.png
        img/slider-track@2x.png
        img/slider-handle.png
        img/slider-handle@2x.png
        img/switch.png
        img/switch@2x.png
        svg/vector-knob.svg
        svg/slider-track.svg
        svg/slider-handle.svg
)

# Widget demo example (retained-mode widget system) - requires Graphite
if(SKIA_USE_GRAPHITE)
add_executable(widget_demo
    examples/widgets/main.cpp
    examples/widgets/widget_demo.cpp
    examples/widgets/widget_demo.h
)
target_link_libraries(widget_demo PRIVATE mgfx example_common)
set_target_properties(widget_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(widget_demo)
target_copy_webgpu_binaries(widget_demo)
target_copy_sdl3_binaries(widget_demo)
target_copy_mgfx_binaries(widget_demo)
if(SKIA_USE_GRAPHITE)
  configure_emscripten_target(widget_demo)
endif()
endif()

# Widget Library demo example (showcases all control types) - requires Graphite
if(SKIA_USE_GRAPHITE)
add_executable(widget_library_demo
    examples/widget_library/main.cpp
    examples/widget_library/widget_library_demo.cpp
    examples/widget_library/widget_library_demo.h
)
target_link_libraries(widget_library_demo PRIVATE mgfx example_common)
set_target_properties(widget_library_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(widget_library_demo)
target_copy_webgpu_binaries(widget_library_demo)
target_copy_sdl3_binaries(widget_library_demo)
target_copy_mgfx_binaries(widget_library_demo)
if(SKIA_USE_GRAPHITE)
  configure_emscripten_target(widget_library_demo)
endif()
mgfx_embed_resources(TARGET widget_library_demo
    BASE_DIR examples/widget_library/resources
    RESOURCES
        img/knob.png
        img/knob@2x.png
        img/knob-rotate.png
        img/knob-rotate@2x.png
        img/button.png
        img/button@2x.png
        img/slider-track.png
        img/slider-track@2x.png
        img/slider-handle.png
        img/slider-handle@2x.png
        img/switch.png
        img/switch@2x.png
        svg/vector-knob.svg
        svg/slider-track.svg
        svg/slider-handle.svg
        svg/hslider-track.svg
        svg/hslider-handle.svg
)
endif()

# Glass widgets demo example (shader-based glass controls) - requires Graphite
if(SKIA_USE_GRAPHITE)
add_executable(glass_widgets_demo
    examples/glass_widgets/main.cpp
    examples/glass_widgets/glass_widgets_demo.cpp
    examples/glass_widgets/glass_widgets_demo.h
)
target_link_libraries(glass_widgets_demo PRIVATE mgfx example_common)
set_target_properties(glass_widgets_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(glass_widgets_demo)
target_copy_webgpu_binaries(glass_widgets_demo)
target_copy_sdl3_binaries(glass_widgets_demo)
target_copy_mgfx_binaries(glass_widgets_demo)
if(SKIA_USE_GRAPHITE)
  configure_emscripten_target(glass_widgets_demo)
  # (it reads its shaders from the folder of its source file)
  mgfx_web_embed(glass_widgets_demo
    ${CMAKE_SOURCE_DIR}/examples/glass_widgets/shaders
    ${CMAKE_SOURCE_DIR}/examples/glass_widgets/shaders)
endif()
endif()

# Paragraph demo example (only when SkParagraph is enabled) - requires Graphite
if(MGFX_ENABLE_SKPARAGRAPH AND (SKIA_USE_GRAPHITE))
  add_executable(paragraph_demo
      examples/paragraph/main.cpp
      examples/paragraph/paragraph_demo.cpp
      examples/paragraph/paragraph_demo.h
  )
  target_link_libraries(paragraph_demo PRIVATE mgfx example_common)
  set_target_properties(paragraph_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(paragraph_demo)
  target_copy_webgpu_binaries(paragraph_demo)
  target_copy_sdl3_binaries(paragraph_demo)
  target_copy_mgfx_binaries(paragraph_demo)
  if(SKIA_USE_GRAPHITE)
    configure_emscripten_target(paragraph_demo)
  endif()
  mgfx_embed_resources(TARGET paragraph_demo
      BASE_DIR examples/paragraph/fonts
      RESOURCES
          Roboto-Regular.ttf
          Roboto-Bold.ttf
          DroidSans.ttf
          Akronim-Regular.ttf
          Inconsolata-Medium.ttf
          SourceCodePro-Regular.ttf
  )
endif()

# Markdown demo example (only when markdown and SkParagraph are enabled) - requires Graphite
if(MGFX_ENABLE_MARKDOWN AND MGFX_ENABLE_SKPARAGRAPH AND (SKIA_USE_GRAPHITE))
  add_executable(markdown_demo
      examples/markdown/main.cpp
      examples/markdown/markdown_demo.cpp
      examples/markdown/markdown_demo.h
  )
  target_link_libraries(markdown_demo PRIVATE mgfx example_common)
  set_target_properties(markdown_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(markdown_demo)
  target_copy_webgpu_binaries(markdown_demo)
  target_copy_sdl3_binaries(markdown_demo)
  target_copy_mgfx_binaries(markdown_demo)
  if(SKIA_USE_GRAPHITE)
    configure_emscripten_target(markdown_demo)
  endif()
endif()

# Shader demo example (SkSL runtime shaders) - requires Graphite
if(SKIA_USE_GRAPHITE)
add_executable(shader_demo
    examples/shader/main.cpp
    examples/shader/shader_demo.cpp
    examples/shader/shader_demo.h
)
target_link_libraries(shader_demo PRIVATE mgfx example_common)
set_target_properties(shader_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(shader_demo)
target_copy_webgpu_binaries(shader_demo)
target_copy_sdl3_binaries(shader_demo)
target_copy_mgfx_binaries(shader_demo)
if(SKIA_USE_GRAPHITE)
  configure_emscripten_target(shader_demo)
endif()
mgfx_embed_resources(TARGET shader_demo
    BASE_DIR examples/shader/shaders
    RESOURCES
        ether.sksl
        flame.sksl
        grayscale_filter.sksl
        holographic.sksl
        hue_wheel.sksl
        iridescence.sksl
        julia.sksl
        liquid_glass.sksl
        mandelbrot.sksl
        matrix_rain.sksl
        metaballs.sksl
        neon_plasma.sksl
        plasma.sksl
        rainbow.sksl
        rings.sksl
        rn_plasma.sksl
        simplicity.sksl
        soft_light_blender.sksl
        star_nest.sksl
)
mgfx_embed_resources(TARGET shader_demo
    BASE_DIR examples/shader/resources
    RESOURCES
        sloplugins.jpg
)
endif()
# Lygia shader library demo - requires Graphite
if(SKIA_USE_GRAPHITE)
add_executable(lygia_demo
    examples/lygia/main.cpp
    examples/lygia/lygia_demo.cpp
    examples/lygia/lygia_demo.h
)
target_link_libraries(lygia_demo PRIVATE mgfx example_common)
set_target_properties(lygia_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(lygia_demo)
target_copy_webgpu_binaries(lygia_demo)
target_copy_sdl3_binaries(lygia_demo)
target_copy_mgfx_binaries(lygia_demo)
if(SKIA_USE_GRAPHITE)
  configure_emscripten_target(lygia_demo)
endif()
mgfx_embed_resources(TARGET lygia_demo
    BASE_DIR examples/lygia/shaders
    RESOURCES
        fbm_clouds.sksl
        hue_rotation.sksl
        noise_terrain.sksl
        palette_waves.sksl
        sdf_flower.sksl
        sdf_morphing.sksl
        sdf_neon_glow.sksl
        sdf_shapes.sksl
        simplex_flow.sksl
        voronoi_cells.sksl
        worley_texture.sksl
)
endif()

# Post-processing demo (requires Graphite)
if(SKIA_USE_GRAPHITE)
  add_executable(postprocess_demo
      examples/postprocess/main.cpp
      examples/postprocess/postprocess_demo.cpp
      examples/postprocess/postprocess_demo.h
  )
  target_link_libraries(postprocess_demo PRIVATE mgfx example_common)
  set_target_properties(postprocess_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(postprocess_demo)
  target_copy_webgpu_binaries(postprocess_demo)
  target_copy_sdl3_binaries(postprocess_demo)
  target_copy_mgfx_binaries(postprocess_demo)
  configure_emscripten_target(postprocess_demo)
endif()

# Showcase demo for marketing video (requires Graphite)
if(SKIA_USE_GRAPHITE)
  add_executable(showcase_demo
      examples/showcase/main.cpp
      examples/showcase/showcase_demo.cpp
      examples/showcase/showcase_demo.h
  )
  target_link_libraries(showcase_demo PRIVATE mgfx glm::glm example_common)
  set_target_properties(showcase_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(showcase_demo)
  target_copy_webgpu_binaries(showcase_demo)
  target_copy_sdl3_binaries(showcase_demo)
  target_copy_mgfx_binaries(showcase_demo)
  configure_emscripten_target(showcase_demo)

  # Embed shaders for showcase
  mgfx_embed_resources(TARGET showcase_demo
      BASE_DIR examples/shader/shaders
      RESOURCES
          neon_plasma.sksl
          star_nest.sksl
          metaballs.sksl
          mandelbrot.sksl
          plasma.sksl
  )

  # Embed SVG for 3D scene
  mgfx_embed_resources(TARGET showcase_demo
      BASE_DIR examples/offscreen3d/resources
      RESOURCES
          webgpu.svg
  )
endif()

# JSON-driven Showcase demo (requires Graphite + JS + Markdown)
if(SKIA_USE_GRAPHITE)
  add_executable(showcase_json_demo
      examples/showcase_json/main.cpp
      examples/showcase_json/showcase_config.cpp
      examples/showcase_json/showcase_config.h
      examples/showcase_json/showcase_slide.h
      examples/showcase_json/showcase_slides.cpp
      examples/showcase_json/showcase_slides.h
      examples/showcase_json/showcase_player.cpp
      examples/showcase_json/showcase_player.h
  )
  target_link_libraries(showcase_json_demo PRIVATE mgfx example_common)
  target_include_directories(showcase_json_demo PRIVATE ${CHOC_INCLUDE_DIR})
  set_target_properties(showcase_json_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(showcase_json_demo)
  target_copy_webgpu_binaries(showcase_json_demo)
  target_copy_sdl3_binaries(showcase_json_demo)
  target_copy_mgfx_binaries(showcase_json_demo)
  configure_emscripten_target(showcase_json_demo)

  # Embed default showcase config and content
  mgfx_embed_resources(TARGET showcase_json_demo
      BASE_DIR examples/showcase_json/resources
      RESOURCES
          showcase.json
          slides/intro.md
          slides/features.md
  )

  # Embed sample shaders (reuse from shader_demo)
  mgfx_embed_resources(TARGET showcase_json_demo
      BASE_DIR examples/shader/shaders
      RESOURCES
          neon_plasma.sksl
          star_nest.sksl
          metaballs.sksl
  )

  # Embed JavaScript slides
  mgfx_embed_resources(TARGET showcase_json_demo
      BASE_DIR examples/js_canvas/scripts
      RESOURCES
          skia_logo.js
          synth_pd84.js
  )
endif()

# Offscreen 3D to Skia example (requires Graphite)
if(SKIA_USE_GRAPHITE)
  add_executable(offscreen3d_demo
      examples/offscreen3d/main.cpp
  )
  target_link_libraries(offscreen3d_demo PRIVATE mgfx glm::glm example_common)
  set_target_properties(offscreen3d_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(offscreen3d_demo)
  target_copy_webgpu_binaries(offscreen3d_demo)
  target_copy_sdl3_binaries(offscreen3d_demo)
  target_copy_mgfx_binaries(offscreen3d_demo)
  configure_emscripten_target(offscreen3d_demo)

  # Embed SVG resource into executable
  mgfx_embed_resources(TARGET offscreen3d_demo
      BASE_DIR examples/offscreen3d/resources
      RESOURCES
          webgpu.svg
  )
endif()

# IOSurface bridge demo (Apple only, requires Graphite for Skia compositing)
if(APPLE AND SKIA_USE_GRAPHITE)
  add_executable(iosurface_demo
      examples/iosurface/main.mm
  )
  target_link_libraries(iosurface_demo PRIVATE mgfx example_common
      "-framework Metal"
      "-framework QuartzCore"
  )
  set_target_properties(iosurface_demo PROPERTIES CXX_STANDARD 20)
  set_source_files_properties(examples/iosurface/main.mm PROPERTIES
      COMPILE_FLAGS "-fobjc-arc")
  target_treat_all_warnings_as_errors(iosurface_demo)
  target_copy_webgpu_binaries(iosurface_demo)
  target_copy_sdl3_binaries(iosurface_demo)
  target_copy_mgfx_binaries(iosurface_demo)

  mgfx_embed_resources(TARGET iosurface_demo
      BASE_DIR examples/iosurface/resources
      RESOURCES
          Metal_3_Logo.png
  )
endif()

# JavaScript Canvas example (only when JS is enabled)
if(MGFX_ENABLE_JS)
  add_executable(js_canvas_demo
      cli/script_runner.cpp
  )
  target_link_libraries(js_canvas_demo PRIVATE mgfx example_common)
  if(MSVC)
    # Deep Three.js node-material graphs exceed the default 1 MB Windows stack.
    target_link_options(js_canvas_demo PRIVATE /STACK:8388608)
  endif()
  set_target_properties(js_canvas_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(js_canvas_demo)
  target_copy_webgpu_binaries(js_canvas_demo)
  if(MGFX_BUILD_TESTS AND NOT EMSCRIPTEN AND NOT IOS)
    add_test(NAME js_beat_clock COMMAND js_canvas_demo --headless --frames 3
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/beat_clock.js")
    set_tests_properties(js_beat_clock PROPERTIES TIMEOUT 60
      PASS_REGULAR_EXPRESSION "Beat clock passed")
  endif()
  if(MGFX_BUILD_TESTS AND MGFX_ENABLE_MIDI AND NOT IOS)
    add_test(NAME web_midi COMMAND js_canvas_demo --headless --frames 60
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_midi.js")
    set_tests_properties(web_midi PROPERTIES TIMEOUT 60
      PASS_REGULAR_EXPRESSION "Web MIDI passed")
  endif()

  # Keep the selectable sketches separate from the p5 runtime and adapters.
  set(P5_SKETCH_DIR "${CMAKE_SOURCE_DIR}/examples/p5_js/sketches")
  file(GLOB P5_SKETCHES CONFIGURE_DEPENDS "${P5_SKETCH_DIR}/*.js")
  if(MGFX_ENABLE_LABSOUND AND NOT EMSCRIPTEN)
    target_compile_definitions(js_canvas_demo PRIVATE MGFX_HAS_LABSOUND)
  endif()
  set_property(TARGET js_canvas_demo APPEND PROPERTY LINK_DEPENDS
    ${P5_SKETCHES}
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/js_canvas/scripts/midi.js"
    "${CMAKE_SOURCE_DIR}/cli/p5/host.js"
    "${CMAKE_SOURCE_DIR}/cli/p5/sound.js")
  # Camera and microphone permissions need a macOS app bundle.
  if(APPLE AND (MGFX_ENABLE_CAMERA OR MGFX_ENABLE_LABSOUND))
    set_target_properties(js_canvas_demo PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/examples/js_canvas/Info.plist
    )
    # Copy shared libraries into bundle Frameworks/
    add_custom_command(TARGET js_canvas_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:js_canvas_demo>/../Frameworks
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL3::SDL3>
        $<TARGET_FILE_DIR:js_canvas_demo>/../Frameworks/$<TARGET_FILE_NAME:SDL3::SDL3>
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:mgfx>
        $<TARGET_FILE_DIR:js_canvas_demo>/../Frameworks/$<TARGET_FILE_NAME:mgfx>
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/cmake/templates/icons/mac.icns
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/AppIcon.icns
      COMMENT "Copying shared libraries and icon to js_canvas_demo bundle"
    )
    # Set rpath for bundle
    set_target_properties(js_canvas_demo PROPERTIES
      BUILD_RPATH "@executable_path/../Frameworks"
      INSTALL_RPATH "@executable_path/../Frameworks"
    )
    # Copy JavaScript scripts to bundle Resources
    add_custom_command(TARGET js_canvas_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/examples/js_canvas/scripts
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/cli/p5
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts/p5
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${P5_SKETCH_DIR}
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts/p5/sketches
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/examples/webgpu_js_demo
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts/webgpu
      COMMENT "Copying JavaScript scripts to bundle Resources"
    )
  else()
    # Non-bundle: Copy shared libraries next to executable
    target_copy_sdl3_binaries(js_canvas_demo)
    target_copy_mgfx_binaries(js_canvas_demo)
    configure_emscripten_target(js_canvas_demo)
    mgfx_web_embed(js_canvas_demo
      ${CMAKE_SOURCE_DIR}/examples/js_canvas/scripts /js_canvas_scripts)
    mgfx_web_embed(js_canvas_demo
      ${CMAKE_SOURCE_DIR}/cli/p5 /js_canvas_scripts/p5)
    mgfx_web_embed(js_canvas_demo ${P5_SKETCH_DIR} /js_canvas_scripts/p5/sketches)
    mgfx_web_embed(js_canvas_demo
      ${CMAKE_SOURCE_DIR}/examples/webgpu_js_demo /js_canvas_scripts/webgpu)
    # Copy JavaScript scripts to build directory
    add_custom_command(TARGET js_canvas_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/examples/js_canvas/scripts
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/cli/p5
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts/p5
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${P5_SKETCH_DIR}
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts/p5/sketches
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/examples/webgpu_js_demo
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts/webgpu
      COMMENT "Copying JavaScript scripts to build directory"
    )
  endif()
endif()

# Camera demo example (only when camera is enabled)
if(MGFX_ENABLE_CAMERA)
  add_executable(camera_demo
      examples/camera/main.cpp
      examples/camera/camera_demo.cpp
      examples/camera/camera_demo.h
  )
  target_link_libraries(camera_demo PRIVATE mgfx example_common)
  set_target_properties(camera_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(camera_demo)
  target_copy_webgpu_binaries(camera_demo)

  # macOS: Create app bundle with camera permission Info.plist
  if(APPLE)
    set_target_properties(camera_demo PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/examples/camera/Info.plist
    )
    # Copy shared libraries into bundle Frameworks/
    add_custom_command(TARGET camera_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:camera_demo>/../Frameworks
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL3::SDL3>
        $<TARGET_FILE_DIR:camera_demo>/../Frameworks/$<TARGET_FILE_NAME:SDL3::SDL3>
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:mgfx>
        $<TARGET_FILE_DIR:camera_demo>/../Frameworks/$<TARGET_FILE_NAME:mgfx>
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/cmake/templates/icons/mac.icns
        $<TARGET_FILE_DIR:camera_demo>/../Resources/AppIcon.icns
      COMMENT "Copying shared libraries and icon to camera_demo bundle"
    )
    # Set rpath for bundle
    set_target_properties(camera_demo PROPERTIES
      BUILD_RPATH "@executable_path/../Frameworks"
      INSTALL_RPATH "@executable_path/../Frameworks"
    )
  else()
    # Non-bundle: Copy shared libraries next to executable
    target_copy_sdl3_binaries(camera_demo)
    target_copy_mgfx_binaries(camera_demo)
    configure_emscripten_target(camera_demo)
  endif()
endif()

# WebView demo example (only when webview is enabled)
if(MGFX_ENABLE_WEBVIEW)
  add_executable(webview_demo
      examples/webview/main.cpp
  )
  target_link_libraries(webview_demo PRIVATE mgfx example_common)
  set_target_properties(webview_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(webview_demo)
  target_copy_webgpu_binaries(webview_demo)
  target_copy_sdl3_binaries(webview_demo)
  target_copy_mgfx_binaries(webview_demo)

  if(WIN32)
    add_executable(webview_test EXCLUDE_FROM_ALL examples/webview/test_win.cpp)
    set_target_properties(webview_test PROPERTIES CXX_STANDARD 20)
    target_link_libraries(webview_test PRIVATE mgfx)
    target_treat_all_warnings_as_errors(webview_test)
    add_dependencies(webview_test webview_demo) # Uses its deployed HTML.
  endif()

  # Copy web content to build directory
  add_custom_command(TARGET webview_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/examples/webview/web
      $<TARGET_FILE_DIR:webview_demo>/webview_web
    COMMENT "Copying web content to build directory"
  )
endif()

# WebView SubView demo example (requires both webview and Graphite for Skia background)
if(MGFX_ENABLE_WEBVIEW AND SKIA_USE_GRAPHITE)
  add_executable(webview_subview_demo
      examples/webview_subview/main.cpp
  )
  target_link_libraries(webview_subview_demo PRIVATE mgfx example_common)
  set_target_properties(webview_subview_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(webview_subview_demo)
  target_copy_webgpu_binaries(webview_subview_demo)
  target_copy_sdl3_binaries(webview_subview_demo)
  target_copy_mgfx_binaries(webview_subview_demo)

  # Copy web content to build directory
  add_custom_command(TARGET webview_subview_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/examples/webview_subview/web
      $<TARGET_FILE_DIR:webview_subview_demo>/webview_subview_web
    COMMENT "Copying web content to webview_subview_demo build directory"
  )
endif()

# Monaco Editor demo (requires WebView, JS, and Graphite)
if(MGFX_ENABLE_WEBVIEW AND MGFX_ENABLE_JS AND SKIA_USE_GRAPHITE)
  add_executable(monaco_editor_demo
      examples/monaco_editor/main.cpp
  )
  target_link_libraries(monaco_editor_demo PRIVATE mgfx example_common)
  set_target_properties(monaco_editor_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(monaco_editor_demo)
  target_copy_webgpu_binaries(monaco_editor_demo)
  target_copy_sdl3_binaries(monaco_editor_demo)
  target_copy_mgfx_binaries(monaco_editor_demo)

  # Copy web content
  add_custom_command(TARGET monaco_editor_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/examples/monaco_editor/web
      $<TARGET_FILE_DIR:monaco_editor_demo>/monaco_editor_web
    COMMENT "Copying Monaco editor web content"
  )

  # Copy scripts
  add_custom_command(TARGET monaco_editor_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/examples/monaco_editor/scripts
      $<TARGET_FILE_DIR:monaco_editor_demo>/scripts
    COMMENT "Copying default scripts"
  )
endif()

# Native audiovisual demos driven by the audio playback clock
if(MGFX_ENABLE_PLAYER AND SKIA_USE_GRAPHITE AND NOT EMSCRIPTEN)
  foreach(piece IN ITEMS infinite rotor signal vortex)
    set(demo ${piece}_demo)
    add_executable(${demo}
        examples/${piece}/main.cpp
        examples/${piece}/${demo}.cpp
        examples/${piece}/${demo}.h
    )
    target_link_libraries(${demo} PRIVATE mgfx example_common)
    set_target_properties(${demo} PROPERTIES CXX_STANDARD 20)
    target_treat_all_warnings_as_errors(${demo})
    target_copy_webgpu_binaries(${demo})
    target_copy_sdl3_binaries(${demo})
    target_copy_mgfx_binaries(${demo})
  endforeach()
  target_sources(rotor_demo PRIVATE examples/rotor/score.cpp examples/rotor/gestures.inc)
  target_link_libraries(rotor_demo PRIVATE glm::glm)
  target_sources(signal_demo PRIVATE examples/signal/score.cpp)
  target_sources(vortex_demo PRIVATE examples/vortex/score.cpp)
endif()

# Audio Visualizer demo (requires AudioPlayer, Graphite, and ImGui)
if(MGFX_ENABLE_PLAYER AND SKIA_USE_GRAPHITE AND MGFX_ENABLE_IMGUI)
  add_executable(audio_visualizer
      examples/audio_visualizer/main.cpp
  )
  target_link_libraries(audio_visualizer PRIVATE mgfx example_common)
  set_target_properties(audio_visualizer PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(audio_visualizer)
  target_copy_webgpu_binaries(audio_visualizer)
  target_copy_sdl3_binaries(audio_visualizer)
  target_copy_mgfx_binaries(audio_visualizer)
  configure_emscripten_target(audio_visualizer)
endif()

# JS Audio Visualizer (requires AudioPlayer, JS, and Graphite)
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_JS AND SKIA_USE_GRAPHITE)
  add_executable(js_audio_visualizer examples/js_audio_visualizer/main.cpp)
  target_link_libraries(js_audio_visualizer PRIVATE mgfx example_common)
  set_target_properties(js_audio_visualizer PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(js_audio_visualizer)
  target_copy_webgpu_binaries(js_audio_visualizer)
  target_copy_sdl3_binaries(js_audio_visualizer)
  target_copy_mgfx_binaries(js_audio_visualizer)
  configure_emscripten_target(js_audio_visualizer)
  mgfx_web_embed(js_audio_visualizer
    ${CMAKE_SOURCE_DIR}/examples/js_audio_visualizer/scripts /js_audio_visualizer_scripts)
  add_custom_command(TARGET js_audio_visualizer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/examples/js_audio_visualizer/scripts
      $<TARGET_FILE_DIR:js_audio_visualizer>/js_audio_visualizer_scripts
  )
endif()

# Oscilloscope demo (requires AudioPlayer for audio, ImGui for controls)
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_IMGUI)
  add_executable(oscilloscope_demo
      examples/oscilloscope/main.cpp
  )
  target_link_libraries(oscilloscope_demo PRIVATE mgfx example_common glm::glm)
  target_include_directories(oscilloscope_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/oscilloscope
  )
  set_target_properties(oscilloscope_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(oscilloscope_demo)
  target_copy_webgpu_binaries(oscilloscope_demo)
  target_copy_sdl3_binaries(oscilloscope_demo)
  target_copy_mgfx_binaries(oscilloscope_demo)
  configure_emscripten_target(oscilloscope_demo)
endif()

# Spectrogram demo (requires AudioPlayer for audio, ImGui for controls)
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_IMGUI)
  add_executable(spectrogram_demo
      examples/spectrogram/main.cpp
      examples/spectrogram/resonate_analyzer.cpp
  )
  target_link_libraries(spectrogram_demo PRIVATE
      mgfx example_common glm::glm signalsmith-linear)
  if(APPLE)
    target_link_libraries(spectrogram_demo PRIVATE "-framework Accelerate")
  endif()
  target_include_directories(spectrogram_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/spectrogram
  )
  # Third-party headers: SYSTEM keeps their warnings out of -Werror
  target_include_directories(spectrogram_demo SYSTEM PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/modules/colormap-shaders/include
  )
  set_target_properties(spectrogram_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(spectrogram_demo)
  target_copy_webgpu_binaries(spectrogram_demo)
  target_copy_sdl3_binaries(spectrogram_demo)
  target_copy_mgfx_binaries(spectrogram_demo)
  configure_emscripten_target(spectrogram_demo)
endif()

# Spectral 3D demo (requires AudioPlayer for audio, ImGui for controls)
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_IMGUI)
  add_executable(spectral3d_demo
      examples/spectral3d/main.cpp
  )
  target_link_libraries(spectral3d_demo PRIVATE
      mgfx example_common glm::glm signalsmith-linear)
  target_include_directories(spectral3d_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/spectral3d
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/wgpu_demo
  )
  set_target_properties(spectral3d_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(spectral3d_demo)
  target_copy_webgpu_binaries(spectral3d_demo)
  target_copy_sdl3_binaries(spectral3d_demo)
  target_copy_mgfx_binaries(spectral3d_demo)
  configure_emscripten_target(spectral3d_demo)
endif()

if(MGFX_ENABLE_VIDEO)
  add_executable(video_demo examples/video/main.cpp examples/video/video_demo.cpp)
  target_link_libraries(video_demo PRIVATE mgfx example_common)
  target_treat_all_warnings_as_errors(video_demo)
  target_copy_webgpu_binaries(video_demo)
  target_copy_sdl3_binaries(video_demo)
  target_copy_mgfx_binaries(video_demo)
endif()

# WebGPU Audio Synthesis demo (requires ImGui for controls, SFX for SDL audio)
if(MGFX_ENABLE_SFX AND MGFX_ENABLE_IMGUI)
  add_executable(wgpu_synth
      examples/wgpu_synth/main.cpp
      examples/wgpu_synth/wgpu_synth.cpp
      examples/wgpu_synth/wgpu_synth.h
      examples/wgpu_synth/gpu_synthesizer.cpp
      examples/wgpu_synth/gpu_synthesizer.h
      examples/wgpu_synth/audio_generator.cpp
      examples/wgpu_synth/audio_generator.h
  )
  target_link_libraries(wgpu_synth PRIVATE mgfx example_common)
  target_include_directories(wgpu_synth PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/wgpu_synth
  )
  set_target_properties(wgpu_synth PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(wgpu_synth)
  target_copy_webgpu_binaries(wgpu_synth)
  target_copy_sdl3_binaries(wgpu_synth)
  target_copy_mgfx_binaries(wgpu_synth)
  configure_emscripten_target(wgpu_synth)
endif()

# Chladni plate demo: GPU modal synthesis + sand simulation
# (requires Skia for the UI, ImGui for controls, SFX for SDL audio)
if(SKIA_USE_GRAPHITE AND MGFX_ENABLE_SFX AND MGFX_ENABLE_IMGUI)
  add_executable(chladni_demo
      examples/chladni/main.cpp
      examples/chladni/chladni_demo.cpp
      examples/chladni/chladni_demo.h
      examples/chladni/modal_plate.cpp
      examples/chladni/modal_plate.h
      examples/chladni/plate_visualizer.cpp
      examples/chladni/plate_visualizer.h
      # Shares the SDL audio output with wgpu_synth
      examples/wgpu_synth/audio_generator.cpp
      examples/wgpu_synth/audio_generator.h
  )
  target_link_libraries(chladni_demo PRIVATE mgfx example_common)
  target_include_directories(chladni_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/chladni
      ${CMAKE_CURRENT_SOURCE_DIR}/examples/wgpu_synth
  )
  set_target_properties(chladni_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(chladni_demo)
  target_copy_webgpu_binaries(chladni_demo)
  target_copy_sdl3_binaries(chladni_demo)
  target_copy_mgfx_binaries(chladni_demo)
  configure_emscripten_target(chladni_demo)
endif()

# Aether: 2M-particle choreography with a synthesized score (port of the Swift/Metal app)
if(MGFX_ENABLE_PLAYER AND SKIA_USE_GRAPHITE)
  add_executable(aether_demo
      examples/aether/main.cpp
      examples/aether/aether_demo.cpp
      examples/aether/aether_demo.h
      examples/aether/aether_renderer.cpp
      examples/aether/aether_renderer.h
      examples/aether/aether_score.cpp
      examples/aether/aether_score.h
      examples/aether/aether_timeline.h
  )
  target_link_libraries(aether_demo PRIVATE mgfx example_common)
  set_target_properties(aether_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(aether_demo)
  target_copy_webgpu_binaries(aether_demo)
  target_copy_sdl3_binaries(aether_demo)
  target_copy_mgfx_binaries(aether_demo)
  mgfx_embed_resources(TARGET aether_demo
      BASE_DIR examples/aether/resources
      RESOURCES
          aether.wgsl
  )
endif()

# NanoVG WebGPU demo example
add_executable(nanovg_demo
    examples/nanovg/main.cpp
    examples/nanovg/nanovg_demo.cpp
    examples/nanovg/nanovg_demo.h
    examples/nanovg/nanovg_wgpu.h
    modules/nanovg/src/nanovg.c
    examples/nanovg/demo.c
)
target_include_directories(nanovg_demo PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/nanovg/src
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/nanovg/example
    ${CMAKE_CURRENT_SOURCE_DIR}/examples/nanovg
)
target_link_libraries(nanovg_demo PRIVATE mgfx example_common)
set_target_properties(nanovg_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(nanovg_demo)
target_copy_webgpu_binaries(nanovg_demo)
target_copy_sdl3_binaries(nanovg_demo)
target_copy_mgfx_binaries(nanovg_demo)
configure_emscripten_target(nanovg_demo)
# (it reads NanoVG's own example data, by a path relative to the project root;
# a page's working directory is /)
set(MGFX_NANOVG_EXAMPLE_DATA images entypo.ttf Roboto-Regular.ttf Roboto-Bold.ttf NotoEmoji-Regular.ttf)
foreach(MGFX_NANOVG_EXAMPLE_FILE ${MGFX_NANOVG_EXAMPLE_DATA})
  mgfx_web_embed(nanovg_demo
    ${CMAKE_SOURCE_DIR}/modules/nanovg/example/${MGFX_NANOVG_EXAMPLE_FILE}
    /modules/nanovg/example/${MGFX_NANOVG_EXAMPLE_FILE})
endforeach()

# Suppress warnings from nanovg sources (third-party code and demo helpers)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    set_source_files_properties(modules/nanovg/src/nanovg.c examples/nanovg/demo.c PROPERTIES
        COMPILE_FLAGS "-Wno-sign-compare -Wno-unused-parameter -Wno-float-conversion -Wno-implicit-float-conversion -Wno-double-promotion -Wno-newline-eof -Wno-missing-field-initializers -Wno-misleading-indentation -Wno-shift-negative-value -Wno-implicit-fallthrough -Wno-deprecated-declarations"
    )
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        # GCC false positive in the stb_image copy bundled with nanovg
        set_property(SOURCE modules/nanovg/src/nanovg.c APPEND_STRING PROPERTY COMPILE_FLAGS " -Wno-stringop-overflow")
    endif()
    set_source_files_properties(examples/nanovg/nanovg_demo.cpp PROPERTIES
        COMPILE_FLAGS "-Wno-deprecated-declarations"
    )
elseif(MSVC)
    set_source_files_properties(modules/nanovg/src/nanovg.c examples/nanovg/demo.c PROPERTIES
        COMPILE_FLAGS "/W0"
    )
endif()

endif() # MGFX_BUILD_EXAMPLES

# MGFX browser runtime (Emscripten only): mgfx.js + mgfx.wasm, which run MGFX
# JavaScript UIs in a web page. Built into <build>/web together with a host
# page (wasm/index.html) and a demo project (wasm/stage_project.cmake):
#   python3 -m http.server -d build/web-release/web   # then open localhost:8000
if(EMSCRIPTEN AND MGFX_ENABLE_JS)
  add_executable(mgfx_web
      wasm/mgfx_web.cpp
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
  configure_file(wasm/favicon.svg ${MGFX_WEB_OUTPUT_DIR}/favicon.svg COPYONLY)
  configure_file(wasm/index.html ${MGFX_WEB_OUTPUT_DIR}/index.html COPYONLY)
  set_target_properties(mgfx_web PROPERTIES
    SUFFIX ".js"
    OUTPUT_NAME "mgfx"
    RUNTIME_OUTPUT_DIRECTORY "${MGFX_WEB_OUTPUT_DIR}"
  )

  add_custom_command(TARGET mgfx_web POST_BUILD
    COMMAND ${CMAKE_COMMAND}
      -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
      -DOUTPUT_DIR=${MGFX_WEB_OUTPUT_DIR}
      -DHAS_CAMERA=${MGFX_ENABLE_CAMERA}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/wasm/stage_project.cmake
    COMMENT "Staging the browser runtime's demo project"
  )
endif()

# Waveform demo example
if(SKIA_USE_GRAPHITE AND MGFX_BUILD_EXAMPLES)
  add_executable(waveform_demo
      examples/waveform/main.cpp
      examples/waveform/waveform_demo.cpp
      examples/waveform/waveform_demo.h
  )
  target_link_libraries(waveform_demo PRIVATE mgfx example_common)
  target_include_directories(waveform_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/modules/choc)
  set_target_properties(waveform_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(waveform_demo)
  target_copy_webgpu_binaries(waveform_demo)
  target_copy_sdl3_binaries(waveform_demo)
  target_copy_mgfx_binaries(waveform_demo)
  configure_emscripten_target(waveform_demo)
endif()

# Node editor demo example
if(SKIA_USE_GRAPHITE AND MGFX_BUILD_EXAMPLES)
  add_executable(node_editor_demo
      examples/node_editor_demo/node_editor_demo.cpp
  )
  target_link_libraries(node_editor_demo PRIVATE mgfx example_common)
  set_target_properties(node_editor_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(node_editor_demo)
  target_copy_webgpu_binaries(node_editor_demo)
  target_copy_sdl3_binaries(node_editor_demo)
  target_copy_mgfx_binaries(node_editor_demo)
  configure_emscripten_target(node_editor_demo)
endif()

# AURA 3D Wavetable Synthesizer plugin UI demo (requires Graphite)
# (the sources are not in the repository: built only where they exist)
if(SKIA_USE_GRAPHITE AND MGFX_BUILD_EXAMPLES
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/wavetable_synth/main.cpp")
  add_executable(wavetable_synth_demo
      examples/wavetable_synth/main.cpp
      examples/wavetable_synth/wavetable_synth_demo.cpp
      examples/wavetable_synth/wavetable_synth_demo.h
      examples/wavetable_synth/wavetable_dsp.h
      examples/wavetable_synth/wavetable_3d.h
  )
  target_link_libraries(wavetable_synth_demo PRIVATE
      mgfx example_common glm::glm signalsmith-linear)
  set_target_properties(wavetable_synth_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(wavetable_synth_demo)
  target_copy_webgpu_binaries(wavetable_synth_demo)
  target_copy_sdl3_binaries(wavetable_synth_demo)
  target_copy_mgfx_binaries(wavetable_synth_demo)
endif()

# CLARITY Studio Parametric EQ & Stereo Field Suite demo (requires Graphite)
# (the sources are not in the repository: built only where they exist)
if(SKIA_USE_GRAPHITE AND MGFX_BUILD_EXAMPLES
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/parametric_eq/main.cpp")
  add_executable(parametric_eq_demo
      examples/parametric_eq/main.cpp
      examples/parametric_eq/parametric_eq_demo.cpp
      examples/parametric_eq/parametric_eq_demo.h
      examples/parametric_eq/eq_dsp.h
  )
  target_link_libraries(parametric_eq_demo PRIVATE
      mgfx example_common signalsmith-linear)
  set_target_properties(parametric_eq_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(parametric_eq_demo)
  target_copy_webgpu_binaries(parametric_eq_demo)
  target_copy_sdl3_binaries(parametric_eq_demo)
  target_copy_mgfx_binaries(parametric_eq_demo)
endif()

# CYMATICS Audio-Reactive 131K GPU Compute Particle Visualizer (requires Graphite)
# (the sources are not in the repository: built only where they exist)
if(SKIA_USE_GRAPHITE AND MGFX_BUILD_EXAMPLES
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/cymatics_gpu/main.cpp")
  add_executable(cymatics_gpu_demo
      examples/cymatics_gpu/main.cpp
      examples/cymatics_gpu/cymatics_gpu_demo.cpp
      examples/cymatics_gpu/cymatics_gpu_demo.h
      examples/cymatics_gpu/cymatics_audio.h
  )
  target_link_libraries(cymatics_gpu_demo PRIVATE
      mgfx example_common signalsmith-linear)
  set_target_properties(cymatics_gpu_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(cymatics_gpu_demo)
  target_copy_webgpu_binaries(cymatics_gpu_demo)
  target_copy_sdl3_binaries(cymatics_gpu_demo)
  target_copy_mgfx_binaries(cymatics_gpu_demo)
endif()

# Web builds: an index of the example pages, next to them
if(EMSCRIPTEN AND MGFX_BUILD_EXAMPLES)
  get_property(MGFX_WEB_EXAMPLES GLOBAL PROPERTY MGFX_WEB_EXAMPLES)
  list(SORT MGFX_WEB_EXAMPLES)
  set(MGFX_WEB_INDEX_LINKS "")
  foreach(MGFX_WEB_EXAMPLE ${MGFX_WEB_EXAMPLES})
    install(FILES
      "${CMAKE_BINARY_DIR}/${MGFX_WEB_EXAMPLE}.html"
      "${CMAKE_BINARY_DIR}/${MGFX_WEB_EXAMPLE}.js"
      "${CMAKE_BINARY_DIR}/${MGFX_WEB_EXAMPLE}.wasm"
      DESTINATION . COMPONENT web-examples EXCLUDE_FROM_ALL)
    string(APPEND MGFX_WEB_INDEX_LINKS
           "    <li><a href=\"${MGFX_WEB_EXAMPLE}.html\">${MGFX_WEB_EXAMPLE}</a></li>\n")
  endforeach()
  configure_file(cmake/examples_index.html.in ${CMAKE_BINARY_DIR}/index.html @ONLY)
  configure_file(wasm/favicon.svg ${CMAKE_BINARY_DIR}/favicon.svg COPYONLY)
  install(FILES "${CMAKE_BINARY_DIR}/index.html" "${CMAKE_BINARY_DIR}/favicon.svg"
          DESTINATION . COMPONENT web-examples EXCLUDE_FROM_ALL)
  if(TARGET mgfx_web)
    install(DIRECTORY "${MGFX_WEB_OUTPUT_DIR}"
            DESTINATION . COMPONENT web-examples EXCLUDE_FROM_ALL)
  endif()
endif()
