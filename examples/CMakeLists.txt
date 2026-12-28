# The example applications. The root CMakeLists.txt adds this folder if it exists:
# published source trees do not have it.

if(NOT MGFX_BUILD_EXAMPLES)
  return()
endif()

# Keep the executables at the top of the build folder (build/release/triangle_demo).
if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()

# GLM math library (header-only)
add_subdirectory("${PROJECT_SOURCE_DIR}/modules/glm" "${PROJECT_BINARY_DIR}/modules/glm")

# Signalsmith Linear DSP library (header-only), for the FFT in the spectrum examples
add_subdirectory("${PROJECT_SOURCE_DIR}/modules/signalsmith-linear"
    "${PROJECT_BINARY_DIR}/modules/signalsmith-linear")

# Triangle demo example
add_executable(triangle_demo
    triangle/main.cpp
    triangle/triangle_demo.cpp
    triangle/triangle_demo.h
)
target_link_libraries(triangle_demo PRIVATE mgfx example_common)
set_target_properties(triangle_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(triangle_demo)
target_copy_webgpu_binaries(triangle_demo)
target_copy_sdl3_binaries(triangle_demo)
target_copy_mgfx_binaries(triangle_demo)
configure_emscripten_target(triangle_demo)

# Gaussian splat viewer
add_executable(gaussian_splat_demo
    gaussian_splat/main.cpp
    gaussian_splat/gaussian_splat_demo.cpp
    gaussian_splat/gaussian_splat_demo.h
)
if(NOT EMSCRIPTEN)
  target_sources(gaussian_splat_demo PRIVATE gaussian_splat/benchmark.cpp)
  if(MGFX_BUILD_TESTS AND NOT IOS)
    add_test(NAME gaussian_splat_sort COMMAND gaussian_splat_demo
      --compare-sorts --count 4099 --frames 2)
    set_tests_properties(gaussian_splat_sort PROPERTIES TIMEOUT 60)
  endif()
endif()
target_link_libraries(gaussian_splat_demo PRIVATE mgfx example_common glm::glm)
set_target_properties(gaussian_splat_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(gaussian_splat_demo)
target_copy_webgpu_binaries(gaussian_splat_demo)
target_copy_sdl3_binaries(gaussian_splat_demo)
target_copy_mgfx_binaries(gaussian_splat_demo)
configure_emscripten_target(gaussian_splat_demo)

# GPU particle shape morphing with compute shaders and bloom
add_executable(particle_shapes_demo
    particles/main.cpp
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
      ${CMAKE_CURRENT_SOURCE_DIR}/particles/web
      $<TARGET_FILE_DIR:particle_shapes_demo>/particles_web
    COMMENT "Copying particle shapes web content"
  )
endif()
# Skia demo example
add_executable(skia_demo
    skia/main.cpp
    skia/skia_demo.cpp
    skia/skia_demo.h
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
    preset_interpolator/main.cpp
    preset_interpolator/preset_interpolator.cpp
    preset_interpolator/preset_interpolator.h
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
    backdrop_filters/main.cpp
    backdrop_filters/backdrop_demo.cpp
    backdrop_filters/backdrop_demo.h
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
    event_viewer/main.cpp
    event_viewer/event_viewer.cpp
    event_viewer/event_viewer.h
)
target_link_libraries(event_viewer PRIVATE mgfx example_common)
set_target_properties(event_viewer PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(event_viewer)
target_copy_webgpu_binaries(event_viewer)
target_copy_sdl3_binaries(event_viewer)
target_copy_mgfx_binaries(event_viewer)
configure_emscripten_target(event_viewer)

# Gamepad demo (game controllers: input, rumble, LEDs, touchpad, motion)
add_executable(gamepad_demo
    gamepad/main.cpp
)
target_link_libraries(gamepad_demo PRIVATE mgfx example_common)
set_target_properties(gamepad_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(gamepad_demo)
target_copy_webgpu_binaries(gamepad_demo)
target_copy_sdl3_binaries(gamepad_demo)
target_copy_mgfx_binaries(gamepad_demo)
configure_emscripten_target(gamepad_demo)

# Dialogs test example
add_executable(dialogs_test
    dialogs/main.cpp
    dialogs/dialogs_test.cpp
    dialogs/dialogs_test.h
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
    multiwindow/main.cpp
    multiwindow/multiwindow_demo.cpp
    multiwindow/multiwindow_demo.h
)
target_link_libraries(multiwindow_demo PRIVATE mgfx example_common)
set_target_properties(multiwindow_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(multiwindow_demo)
target_copy_webgpu_binaries(multiwindow_demo)
target_copy_sdl3_binaries(multiwindow_demo)
target_copy_mgfx_binaries(multiwindow_demo)
configure_emscripten_target(multiwindow_demo)

# Popup window demo (lightweight popup windows for menus)
add_executable(popup_window_demo
    popup_window/main.cpp
    popup_window/popup_window_demo.cpp
    popup_window/popup_window_demo.h
)
target_link_libraries(popup_window_demo PRIVATE mgfx example_common)
set_target_properties(popup_window_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(popup_window_demo)
target_copy_webgpu_binaries(popup_window_demo)
target_copy_sdl3_binaries(popup_window_demo)
target_copy_mgfx_binaries(popup_window_demo)

# Transparent window demo
add_executable(transparent_demo
    transparent/main.cpp
)
target_link_libraries(transparent_demo PRIVATE mgfx example_common)
set_target_properties(transparent_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(transparent_demo)
target_copy_webgpu_binaries(transparent_demo)
target_copy_sdl3_binaries(transparent_demo)
target_copy_mgfx_binaries(transparent_demo)

# WebGPU Demo
add_executable(wgpu_demo
    wgpu_demo/main.cpp
    wgpu_demo/wgpu_demo.cpp
    wgpu_demo/wgpu_demo.h
    wgpu_demo/example.h
    wgpu_demo/gpu_util.h
    wgpu_demo/cgltf_impl.cpp
    wgpu_demo/examples/clear_screen.h
    wgpu_demo/examples/triangle.h
    wgpu_demo/examples/spinning_cube.h
    wgpu_demo/examples/textured_quad.h
    wgpu_demo/examples/instancing.h
    wgpu_demo/examples/gradient.h
    wgpu_demo/examples/points.h
    wgpu_demo/examples/lines.h
    wgpu_demo/examples/blending.h
    wgpu_demo/examples/depth_test.h
    wgpu_demo/examples/game_of_life.h
    wgpu_demo/examples/two_cubes.h
    wgpu_demo/examples/wireframe.h
    wgpu_demo/examples/compute_boids.h
    wgpu_demo/examples/cubemap.h
    wgpu_demo/examples/fractal_cube.h
    wgpu_demo/examples/shadow_mapping.h
    wgpu_demo/examples/stencil_mask.h
    wgpu_demo/examples/bloom.h
    wgpu_demo/examples/particle_bloom.h
    wgpu_demo/examples/stack_blur.h
    wgpu_demo/examples/gltf_model.h
    wgpu_demo/examples/pristine_grid.h
    wgpu_demo/examples/slug_text.h
    wgpu_demo/examples/ink_fluid.h
    wgpu_demo/examples/water_pool.h
    wgpu_demo/examples/particle_liquid.h
    wgpu_demo/examples/fft_ocean.h
)
target_include_directories(wgpu_demo PRIVATE
    ${PROJECT_SOURCE_DIR}/modules/cgltf
    ${PROJECT_SOURCE_DIR}/modules/stb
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
    BASE_DIR wgpu_demo/resources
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
    canvas/main.cpp
    canvas/canvas_demo.cpp
    canvas/canvas_demo.h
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
    BASE_DIR canvas/resources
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
add_executable(widget_demo
    widgets/main.cpp
    widgets/widget_demo.cpp
    widgets/widget_demo.h
)
target_link_libraries(widget_demo PRIVATE mgfx example_common)
set_target_properties(widget_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(widget_demo)
target_copy_webgpu_binaries(widget_demo)
target_copy_sdl3_binaries(widget_demo)
target_copy_mgfx_binaries(widget_demo)
configure_emscripten_target(widget_demo)

# Widget Library demo example (showcases all control types) - requires Graphite
add_executable(widget_library_demo
    widget_library/main.cpp
    widget_library/widget_library_demo.cpp
    widget_library/widget_library_demo.h
)
target_link_libraries(widget_library_demo PRIVATE mgfx example_common)
set_target_properties(widget_library_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(widget_library_demo)
target_copy_webgpu_binaries(widget_library_demo)
target_copy_sdl3_binaries(widget_library_demo)
target_copy_mgfx_binaries(widget_library_demo)
configure_emscripten_target(widget_library_demo)
mgfx_embed_resources(TARGET widget_library_demo
    BASE_DIR widget_library/resources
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

# Glass widgets demo example (shader-based glass controls) - requires Graphite
add_executable(glass_widgets_demo
    glass_widgets/main.cpp
    glass_widgets/glass_widgets_demo.cpp
    glass_widgets/glass_widgets_demo.h
)
target_link_libraries(glass_widgets_demo PRIVATE mgfx example_common)
set_target_properties(glass_widgets_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(glass_widgets_demo)
target_copy_webgpu_binaries(glass_widgets_demo)
target_copy_sdl3_binaries(glass_widgets_demo)
target_copy_mgfx_binaries(glass_widgets_demo)
configure_emscripten_target(glass_widgets_demo)
# (it reads its shaders from the folder of its source file)
mgfx_web_embed(glass_widgets_demo
  ${CMAKE_CURRENT_SOURCE_DIR}/glass_widgets/shaders
  ${CMAKE_CURRENT_SOURCE_DIR}/glass_widgets/shaders)

# Paragraph demo example (only when SkParagraph is enabled) - requires Graphite
if(MGFX_ENABLE_SKPARAGRAPH)
  add_executable(paragraph_demo
      paragraph/main.cpp
      paragraph/paragraph_demo.cpp
      paragraph/paragraph_demo.h
  )
  target_link_libraries(paragraph_demo PRIVATE mgfx example_common)
  set_target_properties(paragraph_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(paragraph_demo)
  target_copy_webgpu_binaries(paragraph_demo)
  target_copy_sdl3_binaries(paragraph_demo)
  target_copy_mgfx_binaries(paragraph_demo)
  configure_emscripten_target(paragraph_demo)
  mgfx_embed_resources(TARGET paragraph_demo
      BASE_DIR paragraph/fonts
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
if(MGFX_ENABLE_MARKDOWN AND MGFX_ENABLE_SKPARAGRAPH)
  add_executable(markdown_demo
      markdown/main.cpp
      markdown/markdown_demo.cpp
      markdown/markdown_demo.h
  )
  target_link_libraries(markdown_demo PRIVATE mgfx example_common)
  set_target_properties(markdown_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(markdown_demo)
  target_copy_webgpu_binaries(markdown_demo)
  target_copy_sdl3_binaries(markdown_demo)
  target_copy_mgfx_binaries(markdown_demo)
  configure_emscripten_target(markdown_demo)
endif()

# Shader demo example (SkSL runtime shaders) - requires Graphite
add_executable(shader_demo
    shader/main.cpp
    shader/shader_demo.cpp
    shader/shader_demo.h
)
target_link_libraries(shader_demo PRIVATE mgfx example_common)
set_target_properties(shader_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(shader_demo)
target_copy_webgpu_binaries(shader_demo)
target_copy_sdl3_binaries(shader_demo)
target_copy_mgfx_binaries(shader_demo)
configure_emscripten_target(shader_demo)
mgfx_embed_resources(TARGET shader_demo
    BASE_DIR shader/shaders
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
    BASE_DIR shader/resources
    RESOURCES
        sloplugins.jpg
)
# Lygia shader library demo - requires Graphite
add_executable(lygia_demo
    lygia/main.cpp
    lygia/lygia_demo.cpp
    lygia/lygia_demo.h
)
target_link_libraries(lygia_demo PRIVATE mgfx example_common)
set_target_properties(lygia_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(lygia_demo)
target_copy_webgpu_binaries(lygia_demo)
target_copy_sdl3_binaries(lygia_demo)
target_copy_mgfx_binaries(lygia_demo)
configure_emscripten_target(lygia_demo)
mgfx_embed_resources(TARGET lygia_demo
    BASE_DIR lygia/shaders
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

# Post-processing demo (requires Graphite)
add_executable(postprocess_demo
    postprocess/main.cpp
    postprocess/postprocess_demo.cpp
    postprocess/postprocess_demo.h
)
target_link_libraries(postprocess_demo PRIVATE mgfx example_common)
set_target_properties(postprocess_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(postprocess_demo)
target_copy_webgpu_binaries(postprocess_demo)
target_copy_sdl3_binaries(postprocess_demo)
target_copy_mgfx_binaries(postprocess_demo)
configure_emscripten_target(postprocess_demo)

# Showcase demo for marketing video (requires Graphite)
add_executable(showcase_demo
    showcase/main.cpp
    showcase/showcase_demo.cpp
    showcase/showcase_demo.h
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
    BASE_DIR shader/shaders
    RESOURCES
        neon_plasma.sksl
        star_nest.sksl
        metaballs.sksl
        mandelbrot.sksl
        plasma.sksl
)

# Embed SVG for 3D scene
mgfx_embed_resources(TARGET showcase_demo
    BASE_DIR offscreen3d/resources
    RESOURCES
        webgpu.svg
)

# JSON-driven Showcase demo (requires Graphite + JS + Markdown)
add_executable(showcase_json_demo
    showcase_json/main.cpp
    showcase_json/showcase_config.cpp
    showcase_json/showcase_config.h
    showcase_json/showcase_slide.h
    showcase_json/showcase_slides.cpp
    showcase_json/showcase_slides.h
    showcase_json/showcase_player.cpp
    showcase_json/showcase_player.h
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
    BASE_DIR showcase_json/resources
    RESOURCES
        showcase.json
        slides/intro.md
        slides/features.md
)

# Embed sample shaders (reuse from shader_demo)
mgfx_embed_resources(TARGET showcase_json_demo
    BASE_DIR shader/shaders
    RESOURCES
        neon_plasma.sksl
        star_nest.sksl
        metaballs.sksl
)

# Embed JavaScript slides
mgfx_embed_resources(TARGET showcase_json_demo
    BASE_DIR js_canvas/scripts
    RESOURCES
        skia_logo.js
        synth_pd84.js
)

# Offscreen 3D to Skia example (requires Graphite)
add_executable(offscreen3d_demo
    offscreen3d/main.cpp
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
    BASE_DIR offscreen3d/resources
    RESOURCES
        webgpu.svg
)

# IOSurface bridge demo (Apple only, requires Graphite for Skia compositing)
if(APPLE)
  add_executable(iosurface_demo
      iosurface/main.mm
  )
  target_link_libraries(iosurface_demo PRIVATE mgfx example_common
      "-framework Metal"
      "-framework QuartzCore"
  )
  set_target_properties(iosurface_demo PROPERTIES CXX_STANDARD 20)
  set_source_files_properties(iosurface/main.mm PROPERTIES
      COMPILE_FLAGS "-fobjc-arc")
  target_treat_all_warnings_as_errors(iosurface_demo)
  target_copy_webgpu_binaries(iosurface_demo)
  target_copy_sdl3_binaries(iosurface_demo)
  target_copy_mgfx_binaries(iosurface_demo)

  mgfx_embed_resources(TARGET iosurface_demo
      BASE_DIR iosurface/resources
      RESOURCES
          Metal_3_Logo.png
  )
endif()

# JavaScript Canvas example (only when JS is enabled)
if(MGFX_ENABLE_JS)
  add_executable(js_canvas_demo
      ${PROJECT_SOURCE_DIR}/tools/cli/script_runner.cpp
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
      "${PROJECT_SOURCE_DIR}/tests/beat_clock.js")
    set_tests_properties(js_beat_clock PROPERTIES TIMEOUT 60
      PASS_REGULAR_EXPRESSION "Beat clock passed")
  endif()
  if(MGFX_BUILD_TESTS AND MGFX_ENABLE_MIDI AND NOT IOS)
    add_test(NAME web_midi COMMAND js_canvas_demo --headless --frames 60
      "${PROJECT_SOURCE_DIR}/tests/web_midi.js")
    set_tests_properties(web_midi PROPERTIES TIMEOUT 60
      PASS_REGULAR_EXPRESSION "Web MIDI passed")
  endif()

  # Keep the selectable sketches separate from the p5 runtime and adapters.
  set(P5_SKETCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/p5_js/sketches")
  file(GLOB P5_SKETCHES CONFIGURE_DEPENDS "${P5_SKETCH_DIR}/*.js")
  if(MGFX_ENABLE_LABSOUND AND NOT EMSCRIPTEN)
    target_compile_definitions(js_canvas_demo PRIVATE MGFX_HAS_LABSOUND)
  endif()
  set_property(TARGET js_canvas_demo APPEND PROPERTY LINK_DEPENDS
    ${P5_SKETCHES}
    "${CMAKE_CURRENT_SOURCE_DIR}/js_canvas/scripts/midi.js"
    "${PROJECT_SOURCE_DIR}/tools/cli/p5/host.js"
    "${PROJECT_SOURCE_DIR}/tools/cli/p5/sound.js")
  # Camera and microphone permissions need a macOS app bundle.
  if(APPLE AND (MGFX_ENABLE_CAMERA OR MGFX_ENABLE_LABSOUND))
    set_target_properties(js_canvas_demo PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/js_canvas/Info.plist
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
        ${PROJECT_SOURCE_DIR}/cmake/templates/icons/mac.icns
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
        ${CMAKE_CURRENT_SOURCE_DIR}/js_canvas/scripts
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${PROJECT_SOURCE_DIR}/tools/cli/p5
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts/p5
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${P5_SKETCH_DIR}
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts/p5/sketches
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/webgpu_js_demo
        $<TARGET_FILE_DIR:js_canvas_demo>/../Resources/js_canvas_scripts/webgpu
      COMMENT "Copying JavaScript scripts to bundle Resources"
    )
  else()
    # Non-bundle: Copy shared libraries next to executable
    target_copy_sdl3_binaries(js_canvas_demo)
    target_copy_mgfx_binaries(js_canvas_demo)
    configure_emscripten_target(js_canvas_demo)
    mgfx_web_embed(js_canvas_demo
      ${CMAKE_CURRENT_SOURCE_DIR}/js_canvas/scripts /js_canvas_scripts)
    mgfx_web_embed(js_canvas_demo
      ${PROJECT_SOURCE_DIR}/tools/cli/p5 /js_canvas_scripts/p5)
    mgfx_web_embed(js_canvas_demo ${P5_SKETCH_DIR} /js_canvas_scripts/p5/sketches)
    mgfx_web_embed(js_canvas_demo
      ${CMAKE_CURRENT_SOURCE_DIR}/webgpu_js_demo /js_canvas_scripts/webgpu)
    # Copy JavaScript scripts to build directory
    add_custom_command(TARGET js_canvas_demo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/js_canvas/scripts
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${PROJECT_SOURCE_DIR}/tools/cli/p5
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts/p5
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${P5_SKETCH_DIR}
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts/p5/sketches
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/webgpu_js_demo
        $<TARGET_FILE_DIR:js_canvas_demo>/js_canvas_scripts/webgpu
      COMMENT "Copying JavaScript scripts to build directory"
    )
  endif()
endif()

# Camera demo example (only when camera is enabled)
if(MGFX_ENABLE_CAMERA)
  add_executable(camera_demo
      camera/main.cpp
      camera/camera_demo.cpp
      camera/camera_demo.h
  )
  target_link_libraries(camera_demo PRIVATE mgfx example_common)
  set_target_properties(camera_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(camera_demo)
  target_copy_webgpu_binaries(camera_demo)

  # macOS: Create app bundle with camera permission Info.plist
  if(APPLE)
    set_target_properties(camera_demo PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/camera/Info.plist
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
        ${PROJECT_SOURCE_DIR}/cmake/templates/icons/mac.icns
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
      webview/main.cpp
  )
  target_link_libraries(webview_demo PRIVATE mgfx example_common)
  set_target_properties(webview_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(webview_demo)
  target_copy_webgpu_binaries(webview_demo)
  target_copy_sdl3_binaries(webview_demo)
  target_copy_mgfx_binaries(webview_demo)

  if(WIN32)
    add_executable(webview_test EXCLUDE_FROM_ALL webview/test_win.cpp)
    set_target_properties(webview_test PROPERTIES CXX_STANDARD 20)
    target_link_libraries(webview_test PRIVATE mgfx)
    target_treat_all_warnings_as_errors(webview_test)
    add_dependencies(webview_test webview_demo) # Uses its deployed HTML.
  endif()

  # Copy web content to build directory
  add_custom_command(TARGET webview_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_CURRENT_SOURCE_DIR}/webview/web
      $<TARGET_FILE_DIR:webview_demo>/webview_web
    COMMENT "Copying web content to build directory"
  )
endif()

# WebView SubView demo example (requires both webview and Graphite for Skia background)
if(MGFX_ENABLE_WEBVIEW)
  add_executable(webview_subview_demo
      webview_subview/main.cpp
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
      ${CMAKE_CURRENT_SOURCE_DIR}/webview_subview/web
      $<TARGET_FILE_DIR:webview_subview_demo>/webview_subview_web
    COMMENT "Copying web content to webview_subview_demo build directory"
  )
endif()

# Monaco Editor demo (requires WebView, JS, and Graphite)
if(MGFX_ENABLE_WEBVIEW AND MGFX_ENABLE_JS)
  add_executable(monaco_editor_demo
      monaco_editor/main.cpp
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
      ${CMAKE_CURRENT_SOURCE_DIR}/monaco_editor/web
      $<TARGET_FILE_DIR:monaco_editor_demo>/monaco_editor_web
    COMMENT "Copying Monaco editor web content"
  )

  # Copy scripts
  add_custom_command(TARGET monaco_editor_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_CURRENT_SOURCE_DIR}/monaco_editor/scripts
      $<TARGET_FILE_DIR:monaco_editor_demo>/scripts
    COMMENT "Copying default scripts"
  )
endif()

# Audiovisual demos driven by the audio playback clock
if(MGFX_ENABLE_PLAYER)
  foreach(piece IN ITEMS infinite rotor signal vortex)
    set(demo ${piece}_demo)
    add_executable(${demo}
        ${piece}/main.cpp
        ${piece}/${demo}.cpp
        ${piece}/${demo}.h
    )
    target_link_libraries(${demo} PRIVATE mgfx example_common)
    set_target_properties(${demo} PROPERTIES CXX_STANDARD 20)
    target_treat_all_warnings_as_errors(${demo})
    target_copy_webgpu_binaries(${demo})
    target_copy_sdl3_binaries(${demo})
    target_copy_mgfx_binaries(${demo})
    configure_emscripten_target(${demo})
  endforeach()
  target_sources(rotor_demo PRIVATE rotor/score.cpp rotor/gestures.inc)
  target_link_libraries(rotor_demo PRIVATE glm::glm)
  target_sources(signal_demo PRIVATE signal/score.cpp)
  target_sources(vortex_demo PRIVATE vortex/score.cpp)
endif()

# Audio Visualizer demo (requires AudioPlayer, Graphite, and ImGui)
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_IMGUI)
  add_executable(audio_visualizer
      audio_visualizer/main.cpp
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
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_JS)
  add_executable(js_audio_visualizer js_audio_visualizer/main.cpp)
  target_link_libraries(js_audio_visualizer PRIVATE mgfx example_common)
  set_target_properties(js_audio_visualizer PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(js_audio_visualizer)
  target_copy_webgpu_binaries(js_audio_visualizer)
  target_copy_sdl3_binaries(js_audio_visualizer)
  target_copy_mgfx_binaries(js_audio_visualizer)
  configure_emscripten_target(js_audio_visualizer)
  mgfx_web_embed(js_audio_visualizer
    ${CMAKE_CURRENT_SOURCE_DIR}/js_audio_visualizer/scripts /js_audio_visualizer_scripts)
  add_custom_command(TARGET js_audio_visualizer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_CURRENT_SOURCE_DIR}/js_audio_visualizer/scripts
      $<TARGET_FILE_DIR:js_audio_visualizer>/js_audio_visualizer_scripts
  )
endif()

# Oscilloscope demo (requires AudioPlayer for audio, ImGui for controls)
if(MGFX_ENABLE_PLAYER AND MGFX_ENABLE_IMGUI)
  add_executable(oscilloscope_demo
      oscilloscope/main.cpp
  )
  target_link_libraries(oscilloscope_demo PRIVATE mgfx example_common glm::glm)
  target_include_directories(oscilloscope_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/oscilloscope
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
      spectrogram/main.cpp
      spectrogram/resonate_analyzer.cpp
  )
  target_link_libraries(spectrogram_demo PRIVATE
      mgfx example_common glm::glm signalsmith-linear)
  if(APPLE)
    target_link_libraries(spectrogram_demo PRIVATE "-framework Accelerate")
  endif()
  target_include_directories(spectrogram_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram
  )
  # Third-party headers: SYSTEM keeps their warnings out of -Werror
  target_include_directories(spectrogram_demo SYSTEM PRIVATE
      ${PROJECT_SOURCE_DIR}/modules/colormap-shaders/include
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
      spectral3d/main.cpp
  )
  target_link_libraries(spectral3d_demo PRIVATE
      mgfx example_common glm::glm signalsmith-linear)
  target_include_directories(spectral3d_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/spectral3d
      ${CMAKE_CURRENT_SOURCE_DIR}/wgpu_demo
  )
  set_target_properties(spectral3d_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(spectral3d_demo)
  target_copy_webgpu_binaries(spectral3d_demo)
  target_copy_sdl3_binaries(spectral3d_demo)
  target_copy_mgfx_binaries(spectral3d_demo)
  configure_emscripten_target(spectral3d_demo)
endif()

if(MGFX_ENABLE_VIDEO)
  add_executable(video_demo video/main.cpp video/video_demo.cpp)
  target_link_libraries(video_demo PRIVATE mgfx example_common)
  target_treat_all_warnings_as_errors(video_demo)
  target_copy_webgpu_binaries(video_demo)
  target_copy_sdl3_binaries(video_demo)
  target_copy_mgfx_binaries(video_demo)
endif()

# WebGPU Audio Synthesis demo (requires ImGui for controls, SFX for SDL audio)
if(MGFX_ENABLE_SFX AND MGFX_ENABLE_IMGUI)
  add_executable(wgpu_synth
      wgpu_synth/main.cpp
      wgpu_synth/wgpu_synth.cpp
      wgpu_synth/wgpu_synth.h
      wgpu_synth/gpu_synthesizer.cpp
      wgpu_synth/gpu_synthesizer.h
      wgpu_synth/audio_generator.cpp
      wgpu_synth/audio_generator.h
  )
  target_link_libraries(wgpu_synth PRIVATE mgfx example_common)
  target_include_directories(wgpu_synth PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/wgpu_synth
  )
  set_target_properties(wgpu_synth PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(wgpu_synth)
  target_copy_webgpu_binaries(wgpu_synth)
  target_copy_sdl3_binaries(wgpu_synth)
  target_copy_mgfx_binaries(wgpu_synth)
  configure_emscripten_target(wgpu_synth)
endif()

# Honey: 3D particle-in-cell fluid simulation and volume rendering
add_executable(honey_demo
    honey/main.cpp
    honey/honey_demo.cpp
    honey/honey_demo.h
)
target_link_libraries(honey_demo PRIVATE mgfx example_common)
set_target_properties(honey_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(honey_demo)
target_copy_webgpu_binaries(honey_demo)
target_copy_sdl3_binaries(honey_demo)
target_copy_mgfx_binaries(honey_demo)
configure_emscripten_target(honey_demo)
mgfx_embed_resources(TARGET honey_demo
    BASE_DIR honey/resources
    RESOURCES
        fluid.wgsl
        honey.wgsl
)

# Chladni plate demo: GPU modal synthesis + sand simulation
# (requires Skia for the UI, ImGui for controls, SFX for SDL audio)
if(MGFX_ENABLE_SFX AND MGFX_ENABLE_IMGUI)
  add_executable(chladni_demo
      chladni/main.cpp
      chladni/chladni_demo.cpp
      chladni/chladni_demo.h
      chladni/modal_plate.cpp
      chladni/modal_plate.h
      chladni/plate_visualizer.cpp
      chladni/plate_visualizer.h
      # Shares the SDL audio output with wgpu_synth
      wgpu_synth/audio_generator.cpp
      wgpu_synth/audio_generator.h
  )
  target_link_libraries(chladni_demo PRIVATE mgfx example_common)
  target_include_directories(chladni_demo PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/chladni
      ${CMAKE_CURRENT_SOURCE_DIR}/wgpu_synth
  )
  set_target_properties(chladni_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(chladni_demo)
  target_copy_webgpu_binaries(chladni_demo)
  target_copy_sdl3_binaries(chladni_demo)
  target_copy_mgfx_binaries(chladni_demo)
  configure_emscripten_target(chladni_demo)
endif()

# Aether: 2M-particle choreography with a synthesized score (port of the Swift/Metal app)
if(MGFX_ENABLE_PLAYER)
  add_executable(aether_demo
      aether/main.cpp
      aether/aether_demo.cpp
      aether/aether_demo.h
      aether/aether_renderer.cpp
      aether/aether_renderer.h
      aether/aether_score.cpp
      aether/aether_score.h
      aether/aether_timeline.h
  )
  target_link_libraries(aether_demo PRIVATE mgfx example_common)
  set_target_properties(aether_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors(aether_demo)
  target_copy_webgpu_binaries(aether_demo)
  target_copy_sdl3_binaries(aether_demo)
  target_copy_mgfx_binaries(aether_demo)
  configure_emscripten_target(aether_demo)
  mgfx_embed_resources(TARGET aether_demo
      BASE_DIR aether/resources
      RESOURCES
          aether.wgsl
  )
endif()

# NanoVG WebGPU demo example
add_executable(nanovg_demo
    nanovg/main.cpp
    nanovg/nanovg_demo.cpp
    nanovg/nanovg_demo.h
    nanovg/nanovg_wgpu.h
    ${PROJECT_SOURCE_DIR}/modules/nanovg/src/nanovg.c
    nanovg/demo.c
)
target_include_directories(nanovg_demo PRIVATE
    ${PROJECT_SOURCE_DIR}/modules/nanovg/src
    ${PROJECT_SOURCE_DIR}/modules/nanovg/example
    ${CMAKE_CURRENT_SOURCE_DIR}/nanovg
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
    ${PROJECT_SOURCE_DIR}/modules/nanovg/example/${MGFX_NANOVG_EXAMPLE_FILE}
    /modules/nanovg/example/${MGFX_NANOVG_EXAMPLE_FILE})
endforeach()

# Suppress warnings from nanovg sources (third-party code and demo helpers)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    set_source_files_properties(${PROJECT_SOURCE_DIR}/modules/nanovg/src/nanovg.c nanovg/demo.c PROPERTIES
        COMPILE_FLAGS "-Wno-sign-compare -Wno-unused-parameter -Wno-float-conversion -Wno-implicit-float-conversion -Wno-double-promotion -Wno-newline-eof -Wno-missing-field-initializers -Wno-misleading-indentation -Wno-shift-negative-value -Wno-implicit-fallthrough -Wno-deprecated-declarations"
    )
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        # GCC false positive in the stb_image copy bundled with nanovg
        set_property(SOURCE ${PROJECT_SOURCE_DIR}/modules/nanovg/src/nanovg.c APPEND_STRING PROPERTY COMPILE_FLAGS " -Wno-stringop-overflow")
    endif()
    set_source_files_properties(nanovg/nanovg_demo.cpp PROPERTIES
        COMPILE_FLAGS "-Wno-deprecated-declarations"
    )
elseif(MSVC)
    set_source_files_properties(${PROJECT_SOURCE_DIR}/modules/nanovg/src/nanovg.c nanovg/demo.c PROPERTIES
        COMPILE_FLAGS "/W0"
    )
endif()

# Waveform demo example
add_executable(waveform_demo
    waveform/main.cpp
    waveform/waveform_demo.cpp
    waveform/waveform_demo.h
)
target_link_libraries(waveform_demo PRIVATE mgfx example_common)
target_include_directories(waveform_demo PRIVATE ${PROJECT_SOURCE_DIR}/modules/choc)
set_target_properties(waveform_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(waveform_demo)
target_copy_webgpu_binaries(waveform_demo)
target_copy_sdl3_binaries(waveform_demo)
target_copy_mgfx_binaries(waveform_demo)
configure_emscripten_target(waveform_demo)

# Node editor demo example
add_executable(node_editor_demo
    node_editor_demo/node_editor_demo.cpp
)
target_link_libraries(node_editor_demo PRIVATE mgfx example_common)
set_target_properties(node_editor_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors(node_editor_demo)
target_copy_webgpu_binaries(node_editor_demo)
target_copy_sdl3_binaries(node_editor_demo)
target_copy_mgfx_binaries(node_editor_demo)
configure_emscripten_target(node_editor_demo)

# AURA 3D Wavetable Synthesizer plugin UI demo (requires Graphite)
# (the sources are not in the repository: built only where they exist)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/wavetable_synth/main.cpp")
  add_executable(wavetable_synth_demo
      wavetable_synth/main.cpp
      wavetable_synth/wavetable_synth_demo.cpp
      wavetable_synth/wavetable_synth_demo.h
      wavetable_synth/wavetable_dsp.h
      wavetable_synth/wavetable_3d.h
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
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/parametric_eq/main.cpp")
  add_executable(parametric_eq_demo
      parametric_eq/main.cpp
      parametric_eq/parametric_eq_demo.cpp
      parametric_eq/parametric_eq_demo.h
      parametric_eq/eq_dsp.h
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
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cymatics_gpu/main.cpp")
  add_executable(cymatics_gpu_demo
      cymatics_gpu/main.cpp
      cymatics_gpu/cymatics_gpu_demo.cpp
      cymatics_gpu/cymatics_gpu_demo.h
      cymatics_gpu/cymatics_audio.h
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
if(EMSCRIPTEN)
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
  configure_file(${PROJECT_SOURCE_DIR}/cmake/examples_index.html.in ${CMAKE_BINARY_DIR}/index.html @ONLY)
  configure_file(${PROJECT_SOURCE_DIR}/tools/wasm/favicon.svg ${CMAKE_BINARY_DIR}/favicon.svg COPYONLY)
  install(FILES "${CMAKE_BINARY_DIR}/index.html" "${CMAKE_BINARY_DIR}/favicon.svg"
          DESTINATION . COMPONENT web-examples EXCLUDE_FROM_ALL)
  if(TARGET mgfx_web)
    # The example pages are a folder above, and look for these beside them.
    set(MGFX_WEB_RESONANCE resonance_audio.wasm resonance_ambient.bin resonance_reverberant.bin
      resonance_audio.NOTICE.txt)
    list(TRANSFORM MGFX_WEB_RESONANCE PREPEND "${MGFX_WEB_OUTPUT_DIR}/")
    add_custom_target(mgfx_resonance_audio_examples ALL
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MGFX_WEB_RESONANCE} "${CMAKE_BINARY_DIR}")
    add_dependencies(mgfx_resonance_audio_examples mgfx_resonance_audio_web)
    install(FILES ${MGFX_WEB_RESONANCE} DESTINATION . COMPONENT web-examples EXCLUDE_FROM_ALL)
    install(DIRECTORY "${MGFX_WEB_OUTPUT_DIR}"
            DESTINATION . COMPONENT web-examples EXCLUDE_FROM_ALL)
  endif()
endif()
