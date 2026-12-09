if(NOT SKIA_USE_GRAPHITE)
  message(FATAL_ERROR "The SwiftUI glass sketch requires SKIA_USE_GRAPHITE")
endif()
if(NOT MGFX_ENABLE_PLAYER)
  message(FATAL_ERROR "The SwiftUI oscilloscope requires MGFX_ENABLE_PLAYER")
endif()
if(NOT MGFX_ENABLE_JS OR NOT MGFX_ENABLE_WEBVIEW)
  message(FATAL_ERROR "The SwiftUI JavaScript example requires MGFX_ENABLE_JS and MGFX_ENABLE_WEBVIEW")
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
  Bridge/MGFXRenderer.mm Bridge/JavaScriptScene.cpp)
if(NOT IOS AND NOT VISIONOS)
  target_sources(swiftui_glass_renderer PRIVATE Bridge/MGFXCodeEditor.mm)
endif()
target_link_libraries(swiftui_glass_renderer PRIVATE mgfx glm::glm)
target_include_directories(swiftui_glass_renderer PRIVATE ../oscilloscope)
target_compile_options(swiftui_glass_renderer PRIVATE
  "$<$<COMPILE_LANGUAGE:OBJCXX>:-fno-objc-arc>" -Wall -Wextra -Werror)
set_target_properties(swiftui_glass_renderer PROPERTIES CXX_STANDARD 20 OBJCXX_STANDARD 20)

add_executable(swiftui_glass_demo MACOSX_BUNDLE
  App/GlassApp.swift
  Models/SceneParameters.swift
  Views/ContentView.swift
  Views/TweakPane.swift
  Views/OscilloscopePane.swift
  Views/ParameterSlider.swift
  Views/MGFXSurface.swift
  Views/JavaScriptPane.swift
  Views/MonacoEditor.swift
)

set(MGFX_EDITOR_HTML "${CMAKE_CURRENT_SOURCE_DIR}/../monaco_editor/web/editor.html")
set(MGFX_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/Resources/scripts/ribbons.js")
target_sources(swiftui_glass_demo PRIVATE "${MGFX_EDITOR_HTML}" "${MGFX_SCRIPT}")
set_source_files_properties("${MGFX_EDITOR_HTML}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/editor)
set_source_files_properties("${MGFX_SCRIPT}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/scripts)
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

# Swift's single compile/link rule in Ninja does not depend on CMake's
# COPY_OSX_CONTENT rules. Copy assets explicitly before linking as well.
set(MGFX_GLASS_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/swiftui_glass_demo.app/Contents/Resources")
add_custom_target(swiftui_glass_resources
  COMMAND ${CMAKE_COMMAND} -E make_directory "${MGFX_GLASS_RESOURCES}/editor/monaco" "${MGFX_GLASS_RESOURCES}/scripts"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MGFX_EDITOR_HTML}" "${MGFX_GLASS_RESOURCES}/editor/editor.html"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MGFX_SCRIPT}" "${MGFX_GLASS_RESOURCES}/scripts/ribbons.js"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${mgfx_monaco_SOURCE_DIR}/min/vs" "${MGFX_GLASS_RESOURCES}/editor/monaco/vs"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MGFX_MONACO_NOTICES} "${MGFX_GLASS_RESOURCES}/editor/monaco"
  VERBATIM
)
add_dependencies(swiftui_glass_demo swiftui_glass_resources)
# The static bridge keeps MGFX/Skia's C++ compiler flags out of Swift.
target_link_libraries(swiftui_glass_demo PRIVATE swiftui_glass_renderer)
target_include_directories(swiftui_glass_demo PRIVATE Bridge ../oscilloscope)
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
add_executable(swiftui_oscilloscope_smoke EXCLUDE_FROM_ALL tests/oscilloscope_smoke.cpp)
target_link_libraries(swiftui_oscilloscope_smoke PRIVATE mgfx glm::glm)
target_include_directories(swiftui_oscilloscope_smoke PRIVATE ../oscilloscope)
set_target_properties(swiftui_oscilloscope_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_oscilloscope_smoke)

add_executable(swiftui_javascript_smoke EXCLUDE_FROM_ALL
  tests/javascript_smoke.cpp Bridge/JavaScriptScene.cpp)
target_link_libraries(swiftui_javascript_smoke PRIVATE mgfx)
target_include_directories(swiftui_javascript_smoke PRIVATE Bridge)
set_target_properties(swiftui_javascript_smoke PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(swiftui_javascript_smoke)
