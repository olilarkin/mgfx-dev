cmake_minimum_required(VERSION 3.11.0...3.25.0)
project(mygraphics-examples VERSION 1.0.0 LANGUAGES C CXX)

include(FetchContent)
include(utils.cmake)

# Dependencies
if (EMSCRIPTEN)

  add_library(SDL3_SDL3 INTERFACE)
  target_compile_options(SDL3_SDL3 INTERFACE --use-port=sdl3) # NB: This port does not exist yet, emscripten is not supported
  target_link_options(SDL3_SDL3 INTERFACE --use-port=sdl3) # NB: This port does not exist yet, emscripten is not supported
  add_library(SDL3::SDL3 ALIAS SDL3_SDL3)
  function(target_copy_sdl3_binaries)
  endfunction()

  add_library(webgpu INTERFACE)
  target_link_options(webgpu INTERFACE -sUSE_WEBGPU=1)
  function(target_copy_webgpu_binaries)
  endfunction()

else()

  add_subdirectory(modules/SDL)

  FetchContent_Declare(
    webgpu
    URL https://github.com/eliemichel/WebGPU-distribution/archive/refs/tags/main-v0.3.0-alpha.zip
    URL_HASH MD5=ea1195dc6c7661c36aa13ea5b734b86e
  )
  FetchContent_MakeAvailable(webgpu)

  function(target_copy_sdl3_binaries Target)
    add_custom_command(
      TARGET ${Target}
      POST_BUILD
      COMMAND
        ${CMAKE_COMMAND}
        -E copy_if_different
        $<TARGET_FILE:SDL3::SDL3>
        $<TARGET_FILE_DIR:${Target}>
    )
  endfunction()
  
endif()

# The sdl3webgpu target
# NB: We specify a second argument only because this is an out-of-tree
# directory, no need to do this in your case.
add_subdirectory(modules/sdl3webgpu)

# Example
add_executable(mygraphics main.cpp)
target_link_libraries(mygraphics PRIVATE SDL3::SDL3 webgpu sdl3webgpu)
set_target_properties(mygraphics PROPERTIES CXX_STANDARD 17)
target_treat_all_warnings_as_errors(mygraphics)

# Copy wgpu-native or Dawn dll/so/dylib next to the executable
target_copy_webgpu_binaries(mygraphics)
# Copy SDL3.dll/so/dylib next to the executable
target_copy_sdl3_binaries(mygraphics)
