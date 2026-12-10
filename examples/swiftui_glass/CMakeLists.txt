if(NOT SKIA_USE_GRAPHITE)
  message(FATAL_ERROR "The SwiftUI glass sketch requires SKIA_USE_GRAPHITE")
endif()
if(NOT MGFX_ENABLE_PLAYER)
  message(FATAL_ERROR "The SwiftUI oscilloscope requires MGFX_ENABLE_PLAYER")
endif()
if(NOT MGFX_ENABLE_SKPARAGRAPH)
  message(FATAL_ERROR "The SwiftUI paragraph scene requires MGFX_ENABLE_SKPARAGRAPH")
endif()
if(NOT MGFX_ENABLE_JS OR NOT MGFX_ENABLE_WEBVIEW)
  message(FATAL_ERROR "The SwiftUI JavaScript example requires MGFX_ENABLE_JS and MGFX_ENABLE_WEBVIEW")
endif()

# The m158 device archive embeds host-assembled ICU constant data tagged macOS.
# Reassemble that data for iOS in the build tree; leave the shared cache intact.
if(IOS AND NOT CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator" AND TARGET skia_skunicode_icu)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  get_target_property(MGFX_ICU_ARCHIVE skia_skunicode_icu IMPORTED_LOCATION)
  set(MGFX_IOS_ICU_ARCHIVE "${CMAKE_CURRENT_BINARY_DIR}/icu-ios/libskunicode_icu.a")
  add_custom_command(OUTPUT "${MGFX_IOS_ICU_ARCHIVE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/script/repair_icu_data.py"
      "${MGFX_ICU_ARCHIVE}" "${MGFX_IOS_ICU_ARCHIVE}" "${CMAKE_OSX_DEPLOYMENT_TARGET}"
    DEPENDS "${MGFX_ICU_ARCHIVE}" "${CMAKE_CURRENT_SOURCE_DIR}/script/repair_icu_data.py"
    VERBATIM)
  add_custom_target(swiftui_ios_icu_data DEPENDS "${MGFX_IOS_ICU_ARCHIVE}")
  set_target_properties(skia_skunicode_icu PROPERTIES IMPORTED_LOCATION "${MGFX_IOS_ICU_ARCHIVE}")
  add_dependencies(skia_skunicode_icu swiftui_ios_icu_data)
endif()

# Pin the same Monaco release as the existing editor integration. Package its
# assets inside the app; editing works without a CDN or network connection.
FetchContent_Declare(mgfx_monaco
  URL https://registry.npmjs.org/monaco-editor/-/monaco-editor-0.50.0.tgz
  URL_HASH SHA1=44e62b124c8aed224e1d310bbbe6ffd6d5122413
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(mgfx_monaco)

add_library(swiftui_glass_renderer STATIC
  Bridge/ShaderScene.cpp
  ../wgpu_synth/wgpu_synth.cpp ../wgpu_synth/gpu_synthesizer.cpp
  Bridge/ParagraphScene.cpp ../paragraph/paragraph_demo.cpp
  ../chladni/chladni_demo.cpp ../chladni/modal_plate.cpp ../chladni/plate_visualizer.cpp ../wgpu_synth/audio_generator.cpp
  Bridge/MGFXRenderer.mm Bridge/JavaScriptScene.cpp Bridge/ParticleScene.cpp Bridge/SponzaScene.cpp ../wgpu_demo/cgltf_impl.cpp)
if(NOT IOS AND NOT VISIONOS)
  target_sources(swiftui_glass_renderer PRIVATE Bridge/MGFXCodeEditor.mm)
endif()
target_link_libraries(swiftui_glass_renderer PRIVATE mgfx glm::glm jsengine)
target_include_directories(swiftui_glass_renderer PRIVATE ../paragraph ../chladni ../wgpu_synth ../particles ../oscilloscope ../wgpu_demo ../../modules/cgltf)
target_compile_options(swiftui_glass_renderer PRIVATE
  "$<$<COMPILE_LANGUAGE:OBJCXX>:-fno-objc-arc>" -Wall -Wextra -Werror)
set_target_properties(swiftui_glass_renderer PROPERTIES CXX_STANDARD 20 OBJCXX_STANDARD 20)

add_executable(swiftui_glass_demo MACOSX_BUNDLE
  App/GlassApp.swift
  Models/SceneParameters.swift
  Models/CodeDocument.swift
  Models/ShaderPreset.swift
  Models/ShaderDocument.swift
  Views/ContentView.swift
  Views/TweakPane.swift
  Views/ChladniPane.swift
  Views/StringSynthPane.swift
  Views/ParticlePane.swift
  Views/ParagraphPane.swift
  Views/SponzaPane.swift
  Views/OscilloscopePane.swift
  Views/ParameterSlider.swift
  Views/MGFXSurface.swift
  Views/JavaScriptPane.swift
  Views/MonacoEditor.swift
  Views/ShaderPane.swift
  Views/CodeEditorPanel.swift
)

set(MGFX_EDITOR_HTML "${CMAKE_CURRENT_SOURCE_DIR}/../monaco_editor/web/editor.html")
set(MGFX_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/Resources/scripts/bouncing_square.js")
set(MGFX_SHADER_FILES
  flow.sksl plasma.sksl rings.sksl metaballs.sksl aurora.sksl
  kaleidoscope.sksl voronoi.sksl tunnel.sksl julia.sksl)
list(TRANSFORM MGFX_SHADER_FILES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/Resources/shaders/")
target_sources(swiftui_glass_demo PRIVATE "${MGFX_EDITOR_HTML}" "${MGFX_SCRIPT}" ${MGFX_SHADER_FILES})
set_source_files_properties("${MGFX_EDITOR_HTML}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/editor)
set_source_files_properties("${MGFX_SCRIPT}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/scripts)
set_source_files_properties(${MGFX_SHADER_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/shaders)
file(GLOB_RECURSE MGFX_MONACO_ASSETS CONFIGURE_DEPENDS "${mgfx_monaco_SOURCE_DIR}/min/vs/*")
foreach(asset IN LISTS MGFX_MONACO_ASSETS)
  file(RELATIVE_PATH asset_path "${mgfx_monaco_SOURCE_DIR}/min" "${asset}")
  get_filename_component(asset_directory "${asset_path}" DIRECTORY)
  set_source_files_properties("${asset}" PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources/editor/monaco/${asset_directory}")
endforeach()
set(MGFX_MONACO_NOTICES "${mgfx_monaco_SOURCE_DIR}/LICENSE" "${mgfx_monaco_SOURCE_DIR}/ThirdPartyNotices.txt")
set_source_files_properties(${MGFX_MONACO_NOTICES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/editor/monaco)
target_sources(swiftui_glass_demo PRIVATE ${MGFX_MONACO_ASSETS} ${MGFX_MONACO_NOTICES})

# Package the pinned scene, textures, and its license; runtime never reads the
# configure machine's FetchContent cache.
if(NOT MGFX_FETCH_SPONZA)
  message(FATAL_ERROR "The SwiftUI Sponza scene requires MGFX_FETCH_SPONZA=ON")
endif()
include(FetchSponza)
mgfx_fetch_sponza(MGFX_GLASS_SPONZA_GLTF)
if(NOT MGFX_GLASS_SPONZA_GLTF)
  message(FATAL_ERROR "Could not fetch the SwiftUI Sponza assets. Check the download and reconfigure.")
endif()
get_filename_component(MGFX_GLASS_SPONZA_DIR "${MGFX_GLASS_SPONZA_GLTF}" DIRECTORY)

# Swift's single compile/link rule in Ninja does not depend on CMake's
# COPY_OSX_CONTENT rules. Copy assets explicitly before linking as well.
if(IOS OR VISIONOS)
  set(MGFX_GLASS_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/swiftui_glass_demo.app")
  if(VISIONOS)
    set(MGFX_GLASS_PLATFORM_PLIST "<key>MinimumOSVersion</key><string>26.0</string>\n<key>UIDeviceFamily</key><array><integer>7</integer></array>")
  else()
    set(MGFX_GLASS_PLATFORM_PLIST "<key>MinimumOSVersion</key><string>26.0</string>\n<key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>\n<key>LSRequiresIPhoneOS</key><true/>")
  endif()
else()
  set(MGFX_GLASS_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/swiftui_glass_demo.app/Contents/Resources")
  set(MGFX_GLASS_PLATFORM_PLIST "<key>LSMinimumSystemVersion</key><string>26.0</string>\n<key>NSHighResolutionCapable</key><true/>")
endif()
add_custom_target(swiftui_glass_resources
  COMMAND ${CMAKE_COMMAND} -E make_directory "${MGFX_GLASS_RESOURCES}/editor/monaco" "${MGFX_GLASS_RESOURCES}/scripts" "${MGFX_GLASS_RESOURCES}/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MGFX_EDITOR_HTML}" "${MGFX_GLASS_RESOURCES}/editor/editor.html"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MGFX_SCRIPT}" "${MGFX_GLASS_RESOURCES}/scripts/bouncing_square.js"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MGFX_SHADER_FILES} "${MGFX_GLASS_RESOURCES}/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${mgfx_monaco_SOURCE_DIR}/min/vs" "${MGFX_GLASS_RESOURCES}/editor/monaco/vs"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MGFX_MONACO_NOTICES} "${MGFX_GLASS_RESOURCES}/editor/monaco"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${MGFX_GLASS_SPONZA_DIR}" "${MGFX_GLASS_RESOURCES}/Sponza"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/../paragraph/fonts" "${MGFX_GLASS_RESOURCES}/ParagraphFonts"
  VERBATIM
)
add_dependencies(swiftui_glass_demo swiftui_glass_resources)
# The static bridge keeps MGFX/Skia's C++ compiler flags out of Swift.
target_link_libraries(swiftui_glass_demo PRIVATE swiftui_glass_renderer)
if(IOS OR VISIONOS)
  # Swift's Ninja link rule does not infer the runtime of the static C++ bridge.
  target_link_libraries(swiftui_glass_demo PRIVATE c++)
endif()
target_include_directories(swiftui_glass_demo PRIVATE Bridge ../chladni ../wgpu_synth ../oscilloscope ../wgpu_demo)
target_compile_options(swiftui_glass_demo PRIVATE
  "$<$<COMPILE_LANGUAGE:Swift>:-import-objc-header;${CMAKE_CURRENT_SOURCE_DIR}/Bridge/MGFXRenderer.h>"
)
set_target_properties(swiftui_glass_demo PROPERTIES
  CXX_STANDARD 20
  OBJCXX_STANDARD 20
  Swift_LANGUAGE_VERSION 6
  MACOSX_BUNDLE_GUI_IDENTIFIER "org.iplug.mgfx.glasslab"
  MACOSX_BUNDLE_BUNDLE_NAME "MGFX Glass Lab"
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
  XCODE_ATTRIBUTE_MACOSX_DEPLOYMENT_TARGET "26.0"
  XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "26.0"
  XCODE_ATTRIBUTE_XROS_DEPLOYMENT_TARGET "26.0"
  XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/Bridge/MGFXRenderer.h"
  XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
)
# Ninja does not honor Xcode deployment attributes. Scope the Swift minimum
# to this optional app rather than raising the minimum for MGFX itself.
if(NOT IOS AND NOT VISIONOS AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
  target_compile_options(swiftui_glass_demo PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:-target;${CMAKE_HOST_SYSTEM_PROCESSOR}-apple-macosx26.0>")
endif()
# A self-contained bundle uses MGFX_STATIC=ON. Shared builds remain useful for
# local iteration and use the build tree's existing library rpaths.

# Explicit opt-in GPU smoke test; not part of the default app build.
add_executable(swiftui_shader_smoke EXCLUDE_FROM_ALL tests/shader_smoke.cpp Bridge/ShaderScene.cpp)
target_link_libraries(swiftui_shader_smoke PRIVATE mgfx)
target_include_directories(swiftui_shader_smoke PRIVATE Bridge)
set_target_properties(swiftui_shader_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_shader_smoke)

add_executable(swiftui_oscilloscope_smoke EXCLUDE_FROM_ALL tests/oscilloscope_smoke.cpp)
target_link_libraries(swiftui_oscilloscope_smoke PRIVATE mgfx glm::glm)
target_include_directories(swiftui_oscilloscope_smoke PRIVATE ../chladni ../wgpu_synth ../particles ../oscilloscope ../wgpu_demo ../../modules/cgltf)
set_target_properties(swiftui_oscilloscope_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_oscilloscope_smoke)

add_executable(swiftui_paragraph_smoke EXCLUDE_FROM_ALL
  tests/paragraph_smoke.cpp Bridge/ParagraphScene.cpp ../paragraph/paragraph_demo.cpp)
target_link_libraries(swiftui_paragraph_smoke PRIVATE mgfx)
target_include_directories(swiftui_paragraph_smoke PRIVATE Bridge ../paragraph)
set_target_properties(swiftui_paragraph_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_paragraph_smoke)

add_executable(swiftui_javascript_smoke EXCLUDE_FROM_ALL
  tests/javascript_smoke.cpp Bridge/JavaScriptScene.cpp)
target_link_libraries(swiftui_javascript_smoke PRIVATE mgfx)
target_include_directories(swiftui_javascript_smoke PRIVATE Bridge)
set_target_properties(swiftui_javascript_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_javascript_smoke)

add_executable(swiftui_sponza_smoke EXCLUDE_FROM_ALL
  tests/sponza_smoke.cpp Bridge/SponzaScene.cpp ../wgpu_demo/cgltf_impl.cpp)
target_link_libraries(swiftui_sponza_smoke PRIVATE mgfx glm::glm)
target_include_directories(swiftui_sponza_smoke PRIVATE Bridge ../wgpu_demo ../../modules/cgltf)
set_target_properties(swiftui_sponza_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_sponza_smoke)

add_executable(swiftui_particles_smoke EXCLUDE_FROM_ALL
  tests/particles_smoke.cpp Bridge/ParticleScene.cpp)
target_link_libraries(swiftui_particles_smoke PRIVATE mgfx glm::glm jsengine)
target_include_directories(swiftui_particles_smoke PRIVATE Bridge ../particles)
set_target_properties(swiftui_particles_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_particles_smoke)

add_executable(swiftui_chladni_smoke EXCLUDE_FROM_ALL
  tests/chladni_smoke.cpp ../chladni/chladni_demo.cpp ../chladni/modal_plate.cpp
  ../chladni/plate_visualizer.cpp ../wgpu_synth/audio_generator.cpp)
target_link_libraries(swiftui_chladni_smoke PRIVATE mgfx)
target_include_directories(swiftui_chladni_smoke PRIVATE ../chladni ../wgpu_synth)
set_target_properties(swiftui_chladni_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_chladni_smoke)

add_executable(swiftui_synth_smoke EXCLUDE_FROM_ALL
  tests/synth_smoke.cpp ../wgpu_synth/wgpu_synth.cpp
  ../wgpu_synth/gpu_synthesizer.cpp ../wgpu_synth/audio_generator.cpp)
target_link_libraries(swiftui_synth_smoke PRIVATE mgfx)
target_include_directories(swiftui_synth_smoke PRIVATE ../wgpu_synth)
set_target_properties(swiftui_synth_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_synth_smoke)
