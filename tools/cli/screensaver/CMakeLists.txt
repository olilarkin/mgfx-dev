set(MGFX_SAVER_SKETCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sketch" CACHE PATH
    "Folder containing main.js or main.ts and the sketch assets")
set(MGFX_SAVER_MODE "auto" CACHE STRING "Screen saver renderer or p5 adapter")
set_property(CACHE MGFX_SAVER_MODE PROPERTY STRINGS auto raster gpu p5 p5-sound)

if(WIN32)
    if(NOT MGFX_SAVER_MODE MATCHES "^(auto|gpu|raster|p5|p5-sound)$")
        message(FATAL_ERROR "Unknown MGFX_SAVER_MODE: ${MGFX_SAVER_MODE}")
    endif()
    enable_language(RC)
    set(sketch_rc "${CMAKE_CURRENT_BINARY_DIR}/sketch.rc")
    # Restage every build, including import and asset edits outside CMake's source list.
    add_custom_target(saver_resources
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/package.ps1"
            "${MGFX_SAVER_SKETCH_DIR}" "${MGFX_SAVER_MODE}" "${CMAKE_CURRENT_BINARY_DIR}"
        BYPRODUCTS "${sketch_rc}"
        VERBATIM)
    add_executable(mgfx_saver_host WIN32 Saver.cpp "${sketch_rc}")
    add_dependencies(mgfx_saver_host saver_resources)
    target_compile_definitions(mgfx_saver_host PRIVATE UNICODE _UNICODE MGFX_SAVER_MODE="${MGFX_SAVER_MODE}")
    if(MGFX_ENABLE_SKPARAGRAPH)
        # Share the CLI's in-memory SkLoadICU implementation.
        set(icu "${SKIA_SOURCE_DIR}/share/icudtl.dat")
        if(NOT EXISTS "${icu}")
            message(FATAL_ERROR "Cannot embed missing ICU data: ${icu}")
        endif()
        set(icu_rc "${CMAKE_CURRENT_BINARY_DIR}/icu.rc")
        file(CONFIGURE OUTPUT "${icu_rc}" CONTENT "ICU_DATA RCDATA \"${icu}\"\n")
        set_source_files_properties("${icu_rc}" PROPERTIES OBJECT_DEPENDS "${icu}")
        target_sources(mgfx_saver_host PRIVATE "${PROJECT_SOURCE_DIR}/tools/cli/windows.cpp" "${icu_rc}")
        target_compile_definitions(mgfx_saver_host PRIVATE MGFX_CLI_ICU)
    endif()
    target_include_directories(mgfx_saver_host PRIVATE "${PROJECT_SOURCE_DIR}/tools/cli")
    target_link_libraries(mgfx_saver_host PRIVATE mgfx shell32 user32 gdi32)
    set_target_properties(mgfx_saver_host PROPERTIES OUTPUT_NAME "MGFX Sketch"
        SUFFIX ".scr" RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}>")
    add_custom_target(screensaver ALL DEPENDS mgfx_saver_host)
    if(MGFX_BUILD_TESTS)
        add_executable(screensaver_test Test.cpp)
        target_compile_features(screensaver_test PRIVATE cxx_std_20)
        target_link_libraries(screensaver_test PRIVATE user32 gdi32)
        add_dependencies(screensaver_test screensaver)
        add_test(NAME screensaver COMMAND screensaver_test "$<TARGET_FILE:mgfx_saver_host>")
        set_tests_properties(screensaver PROPERTIES TIMEOUT 45)
        add_test(NAME screensaver_invalid_preview COMMAND mgfx_saver_host /p 0)
        set_tests_properties(screensaver_invalid_preview PROPERTIES WILL_FAIL TRUE TIMEOUT 5)
    endif()
    return()
endif()

add_library(mgfx_saver_host MODULE Saver.mm GPU.h)
set_target_properties(mgfx_saver_host PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
target_compile_options(mgfx_saver_host PRIVATE -fobjc-arc)
# Keep the statically linked renderer private. Otherwise dyld can coalesce
# C++ symbols across savers and mix two copies of Dawn's shader compiler.
target_link_options(mgfx_saver_host PRIVATE "LINKER:-no_exported_symbols")
target_link_libraries(mgfx_saver_host PRIVATE mgfx "-framework ScreenSaver" "-framework QuartzCore")

add_executable(screensaver_thumbnail Thumbnail.m)
target_compile_options(screensaver_thumbnail PRIVATE -fobjc-arc)
target_link_libraries(screensaver_thumbnail PRIVATE "-framework AppKit" "-framework ScreenSaver")

if(MGFX_BUILD_SCREENSAVER)
    # Always restage assets so edits and deletions are reflected without relinking.
    add_custom_target(screensaver ALL
        COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/package.sh"
            "$<TARGET_FILE:mgfx_saver_host>" "${MGFX_SAVER_SKETCH_DIR}" "${MGFX_SAVER_MODE}" "${CMAKE_BINARY_DIR}"
        DEPENDS mgfx_saver_host screensaver_thumbnail
        VERBATIM)
endif()

if(MGFX_BUILD_TESTS)
    target_compile_definitions(mgfx_saver_host PRIVATE MGFX_SAVER_TEST)
    add_executable(screensaver_test Test.m)
    target_compile_options(screensaver_test PRIVATE -fobjc-arc)
    target_link_libraries(screensaver_test PRIVATE "-framework AppKit" "-framework ScreenSaver")
    if(TARGET screensaver)
        add_dependencies(screensaver_test screensaver)
        add_test(NAME screensaver COMMAND screensaver_test "${CMAKE_BINARY_DIR}/MGFX Sketch.saver")
        set_tests_properties(screensaver PROPERTIES TIMEOUT 30)
    endif()
endif()
