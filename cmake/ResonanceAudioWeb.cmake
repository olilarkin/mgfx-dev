# ResonanceAudio in browsers (Emscripten only): resonance_audio.wasm, which the
# runtime loads into an AudioWorklet, and the filters of the profiles that are
# too large for every page to download (tools/wasm/resonance_audio.cpp).
include(cmake/FetchLabSound.cmake)

# Built into output_dir, where mgfx.js looks for them
function(mgfx_add_resonance_audio_web output_dir)
  mgfx_fetch_resonance()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(ra "${MGFX_RESONANCE_AUDIO_DIR}")
  set(lab "${MGFX_LABSOUND_DIR}")
  set(obr "${ra}/third_party/open_binaural_renderer")

  # As in LabSound's cmake/resonance.cmake, without the large filters
  file(GLOB_RECURSE sources "${ra}/resonance_audio/*.cc" "${ra}/platforms/common/*.cc"
    "${ra}/third_party/SADIE_hrtf_database/generated/*.cc")
  list(FILTER sources EXCLUDE REGEX "_test\\.cc$|/test_util\\.cc$|/geometrical_acoustics/")
  list(FILTER sources EXCLUDE REGEX "/(ogg_vorbis_recorder|vorbis_stream_encoder|task_thread_pool)\\.cc$")
  add_executable(mgfx_resonance_audio tools/wasm/resonance_audio.cpp
    "${lab}/src/resonance/ResonanceScene.cpp" ${sources} "${obr}/generated/obr_filters_direct.cc"
    "${lab}/third_party/pffft/pffft.c" "${lab}/third_party/pffft/fftpack.c")
  target_include_directories(mgfx_resonance_audio PRIVATE src/js)
  target_include_directories(mgfx_resonance_audio SYSTEM PRIVATE "${lab}/include"
    "${ra}" "${ra}/resonance_audio" "${lab}/third_party/pffft" "${MGFX_EIGEN_DIR}")
  target_compile_definitions(mgfx_resonance_audio PRIVATE EIGEN_MPL2_ONLY RESONANCE_AUDIO_EXTERNAL_ROOM_FILTERS)
  # Optimized in debug builds too: it has 2.7 ms for a block.
  target_compile_options(mgfx_resonance_audio PRIVATE -O3 -msimd128 -msse)
  # No generated JavaScript: the worklet instantiates the module itself.
  target_link_options(mgfx_resonance_audio PRIVATE -O3 -sSTANDALONE_WASM --no-entry
    -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB -sEXPORTED_FUNCTIONS=_malloc,_free)
  set_target_properties(mgfx_resonance_audio PROPERTIES CXX_STANDARD 20
    OUTPUT_NAME resonance_audio SUFFIX ".wasm" RUNTIME_OUTPUT_DIRECTORY "${output_dir}")

  set(filters "")
  foreach(profile IN ITEMS ambient reverberant)
    set(file "${output_dir}/resonance_${profile}.bin")
    add_custom_command(OUTPUT "${file}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${output_dir}"
      COMMAND Python3::Interpreter "${obr}/pack_obr_filters.py" ${profile} "${file}"
      DEPENDS "${obr}/pack_obr_filters.py" "${obr}/generated/obr_filters_${profile}.cc"
      VERBATIM)
    list(APPEND filters "${file}")
  endforeach()
  # Their licenses ask for the notices to go with them.
  configure_file(NOTICE.txt "${output_dir}/resonance_audio.NOTICE.txt" COPYONLY)
  add_custom_target(mgfx_resonance_audio_web DEPENDS mgfx_resonance_audio ${filters})
endfunction()
