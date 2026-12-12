cmake_minimum_required(VERSION 3.24)
project(MgfxWebAudio LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(JSENGINE_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(../../modules/jsengine jsengine EXCLUDE_FROM_ALL)
option(WA_LAB "Prototype LabSound" ON)
option(WA_RUST "Prototype web-audio-api-rs" ON)

include(../../cmake/FetchLabSound.cmake)
if(WA_LAB)
    mgfx_add_labsound()
    add_executable(wa_lab main.cpp lab.cpp)
    target_link_libraries(wa_lab PRIVATE jsengine LabSound)
endif()

if(WA_RUST)
    mgfx_audio_unpack(rust https://static.crates.io/crates/web-audio-api/web-audio-api-1.8.0.crate
        6d772f17a0748f385eeb91ea61bdc698901d71f6b3a111569b98e0a496643711 web-audio-api-1.8.0)
    set(crate "${CMAKE_BINARY_DIR}/web-audio-api-1.8.0")
    set(offline "${crate}/src/context/offline.rs")
    # The pinned crate keeps RenderThread private. Extend its offline context
    # only in the unpacked build tree. No registry or global Cargo edits.
    file(READ "${offline}" source)
    if(NOT source MATCHES "mgfx_render")
        file(APPEND "${offline}" [=[

impl OfflineAudioContext {
    /// Prototype: reuse the device renderer with a caller-owned interleaved buffer.
    pub fn mgfx_render(&mut self, output: &mut [f32]) {
        self.renderer.get_mut().unwrap().as_mut().unwrap().renderer.render(output);
    }
}
]=])
    endif()
    configure_file(Cargo.toml Cargo.toml COPYONLY)
    configure_file(bridge.rs bridge.rs COPYONLY)
    configure_file(Cargo.lock Cargo.lock COPYONLY)
    find_program(CARGO cargo REQUIRED)
    set(archive "${CMAKE_BINARY_DIR}/target/release/${CMAKE_STATIC_LIBRARY_PREFIX}wa_bridge${CMAKE_STATIC_LIBRARY_SUFFIX}")
    add_custom_command(OUTPUT "${archive}"
        COMMAND "${CARGO}" build --release --locked --target-dir "${CMAKE_BINARY_DIR}/target"
        DEPENDS "${CMAKE_BINARY_DIR}/bridge.rs" "${CMAKE_BINARY_DIR}/Cargo.toml"
                "${CMAKE_BINARY_DIR}/Cargo.lock" "${offline}"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" VERBATIM)
    add_custom_target(wa_bridge DEPENDS "${archive}")
    add_executable(wa_rust main.cpp)
    add_dependencies(wa_rust wa_bridge)
    target_link_libraries(wa_rust PRIVATE jsengine "${archive}")
    if(WIN32)
        target_link_libraries(wa_rust PRIVATE ws2_32 userenv advapi32 bcrypt ntdll)
    endif()
endif()
configure_file(api.js api.js COPYONLY)
configure_file(phrase.js phrase.js COPYONLY)
configure_file(chord.js chord.js COPYONLY)
option(WA_STREAM "Also test a live SDL3 callback" OFF)
enable_testing()
if(WA_STREAM)
    find_package(SDL3 CONFIG REQUIRED)
endif()
foreach(engine IN ITEMS lab rust)
    set(probe wa_${engine})
    if(TARGET ${probe})
        add_test(NAME ${probe}_blocks COMMAND ${probe} phrase.js ${engine}.wav)
        add_test(NAME ${probe}_chord COMMAND ${probe} chord.js ${engine}-chord.wav)
        if(WA_STREAM)
            target_sources(${probe} PRIVATE stream.cpp)
            target_compile_definitions(${probe} PRIVATE WA_STREAM)
            target_link_libraries(${probe} PRIVATE SDL3::SDL3)
            if(WIN32 AND TARGET SDL3::SDL3-shared)
                add_custom_command(TARGET ${probe} POST_BUILD COMMAND ${CMAKE_COMMAND} -E
                    copy_if_different $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:${probe}>)
            endif()
            add_test(NAME ${probe}_callback COMMAND ${probe} phrase.js ${engine}-stream.wav --play)
            set_tests_properties(${probe}_callback PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
        endif()
    endif()
endforeach()
if(WA_LAB AND WA_RUST)
    configure_file(../p5_js/sketches/compare.js compare.js COPYONLY)
    configure_file(compare.py compare.py COPYONLY)
endif()
