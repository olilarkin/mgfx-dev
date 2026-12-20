set(MGFX_SAVER_SKETCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sketch" CACHE PATH
    "Folder containing main.js or main.ts and the sketch assets")
set(MGFX_SAVER_MODE "auto" CACHE STRING "Screen saver renderer or p5 adapter")
set_property(CACHE MGFX_SAVER_MODE PROPERTY STRINGS auto raster gpu p5 p5-sound)

add_library(mgfx_saver_host MODULE Saver.mm GPU.h)
set_target_properties(mgfx_saver_host PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
target_compile_options(mgfx_saver_host PRIVATE -fobjc-arc)
target_link_libraries(mgfx_saver_host PRIVATE mgfx "-framework ScreenSaver" "-framework QuartzCore")

add_executable(screensaver_thumbnail Thumbnail.m)
target_compile_options(screensaver_thumbnail PRIVATE -fobjc-arc)
target_link_libraries(screensaver_thumbnail PRIVATE "-framework AppKit" "-framework ScreenSaver")

# Always restage assets so edits and deletions are reflected without relinking.
add_custom_target(screensaver ALL
    COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/package.sh"
        "$<TARGET_FILE:mgfx_saver_host>" "${MGFX_SAVER_SKETCH_DIR}" "${MGFX_SAVER_MODE}" "${CMAKE_BINARY_DIR}"
    DEPENDS mgfx_saver_host screensaver_thumbnail
    VERBATIM)

if(MGFX_BUILD_TESTS)
    target_compile_definitions(mgfx_saver_host PRIVATE MGFX_SAVER_TEST)
    add_executable(screensaver_test Test.m)
    target_compile_options(screensaver_test PRIVATE -fobjc-arc)
    target_link_libraries(screensaver_test PRIVATE "-framework AppKit" "-framework ScreenSaver")
    add_dependencies(screensaver_test screensaver)
    add_test(NAME screensaver COMMAND screensaver_test "${CMAKE_BINARY_DIR}/MGFX Sketch.saver")
    set_tests_properties(screensaver PROPERTIES TIMEOUT 30)
endif()
