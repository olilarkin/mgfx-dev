function(mgfx_audio_unpack url hash dir)
    set(file "${CMAKE_CURRENT_BINARY_DIR}/${dir}.tgz")
    if(NOT EXISTS "${file}")
        file(DOWNLOAD "${url}" "${file}" EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON)
    endif()
    file(SHA256 "${file}" actual)
    if(NOT actual STREQUAL hash)
        message(FATAL_ERROR "Unexpected hash for ${file}")
    endif()
    if(NOT EXISTS "${CMAKE_CURRENT_BINARY_DIR}/${dir}")
        file(ARCHIVE_EXTRACT INPUT "${file}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
endfunction()

function(mgfx_add_labsound)
    if(TARGET LabSound)
        return()
    endif()
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    # The resonance-audio-node branch: LabSound main (b5de2522), the fork's fixes
    # and ResonanceAudioNode
    set(lab 653dfeb0a5ffbbb042a0ebef8ee2d9a21b650e3a)
    set(ny e687b0ed3e68e2cfd82fb9d4caa652dbdce2b762)
    mgfx_audio_unpack(https://codeload.github.com/olilarkin/LabSound/tar.gz/${lab}
        f951f0cc6fd8642b25b3d0c8f579b52bd9f105cbebb8da3a374912fae72068ce LabSound-${lab})
    mgfx_audio_unpack(https://codeload.github.com/LabSound/libnyquist/tar.gz/${ny}
        faf74f33715dc653c2bf3a384ae02776a73d311989f910a05e7b558331632c70 libnyquist-${ny})
    # Build the pinned sources directly. Upstream requires a default hardware
    # backend and configures examples. MGFX drives AudioDevice_Null through SDL.
    set(root "${CMAKE_CURRENT_BINARY_DIR}/LabSound-${lab}")
    set(nqr "${CMAKE_CURRENT_BINARY_DIR}/libnyquist-${ny}")

    # AudioContext, RecorderNode and HRTFPanner still use libnyquist even
    # though MGFX's decodeAudioData uses CHOC.
    file(GLOB codecs "${nqr}/src/*.cpp" "${nqr}/src/*.c" "${nqr}/third_party/wavpack/src/*.c")
    add_library(libnyquist STATIC EXCLUDE_FROM_ALL ${codecs})
    set_target_properties(libnyquist PROPERTIES CXX_STANDARD 14)
    target_include_directories(libnyquist SYSTEM PUBLIC "${nqr}/include" PRIVATE
        "${nqr}/include/libnyquist"
        "${nqr}/src"
        "${nqr}/third_party"
        "${nqr}/third_party/FLAC/src/include"
        "${nqr}/third_party/libogg/include"
        "${nqr}/third_party/libvorbis/include"
        "${nqr}/third_party/libvorbis/src"
        "${nqr}/third_party/musepack/include"
        "${nqr}/third_party/opus/celt"
        "${nqr}/third_party/opus/libopus/include"
        "${nqr}/third_party/opus/opusfile/include"
        "${nqr}/third_party/opus/opusfile/src/include"
        "${nqr}/third_party/opus/silk"
        "${nqr}/third_party/opus/silk/float"
        "${nqr}/third_party/wavpack/include")
    if(WIN32 AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
        # WavPack uses _BitScanReverse and passes LONG* to a DWORD* parameter.
        target_compile_options(libnyquist PRIVATE "$<$<COMPILE_LANGUAGE:C>:-include;intrin.h;-Wno-pointer-sign>")
    endif()

    file(GLOB sources "${root}/src/core/*.cpp" "${root}/src/extended/*.cpp"
        "${root}/src/internal/src/*.cpp")
    add_library(LabSound STATIC EXCLUDE_FROM_ALL ${sources}
        "${root}/src/internal/src/libSampleRate.c"
        "${root}/third_party/ooura/src/fftsg.cpp")
    set_target_properties(LabSound PROPERTIES CXX_STANDARD 17)
    target_include_directories(LabSound SYSTEM PUBLIC "${root}/include" PRIVATE
        "${root}/src" "${root}/src/internal" "${root}/third_party"
        "${root}/third_party/libsamplerate/include")
    target_link_libraries(LabSound PRIVATE libnyquist)
    if(APPLE)
        target_sources(LabSound PRIVATE "${root}/src/internal/FFTFrameAppleAccelerate.cpp")
        target_link_libraries(LabSound PRIVATE "-framework Accelerate")
    else()
        target_sources(LabSound PRIVATE "${root}/third_party/kissfft/src/kiss_fft.cpp"
            "${root}/third_party/kissfft/src/kiss_fftr.cpp")
        target_compile_definitions(LabSound PRIVATE HAVE_STDINT_H=1 HAVE_SINF=1)
    endif()
    if(WIN32)
        target_compile_definitions(LabSound PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(libnyquist PRIVATE _CRT_SECURE_NO_WARNINGS)
    elseif(NOT APPLE)
        find_package(Threads REQUIRED)
        target_link_libraries(LabSound PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
        target_compile_definitions(LabSound PRIVATE USE_KISS_FFT=1 HAVE_SETENV=1)
    endif()

    # Resonance Audio, for ResonanceAudio in scripts: the commit that LabSound's
    # cmake/resonance.cmake pins. Eigen is headers only.
    set(ra b56849389e420522d3e2374329ea49edd15b0f2f)
    mgfx_audio_unpack(https://codeload.github.com/olilarkin/resonance-audio/tar.gz/${ra}
        93847bb545d4a0bb9b068604cf1d3eeaad7c096fa6837a175d91df64d17cc012 resonance-audio-${ra})
    set(LABSOUND_RESONANCE_AUDIO_DIR "${CMAKE_CURRENT_BINARY_DIR}/resonance-audio-${ra}")
    mgfx_audio_unpack(https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.tar.gz
        8586084f71f9bde545ee7fa6d00288b264a2b7ac3607b974e54d13e7162c1c72 eigen-3.4.0)
    set(LABSOUND_EIGEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/eigen-3.4.0")
    include("${root}/cmake/resonance.cmake")
    labsound_add_resonance()
    set_target_properties(LabSoundResonance PROPERTIES EXCLUDE_FROM_ALL ON)
endfunction()
