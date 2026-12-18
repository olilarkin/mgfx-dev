function(mgfx_enable_midi)
  if(EMSCRIPTEN)
    message(FATAL_ERROR "MGFX_ENABLE_MIDI requires a native build")
  endif()

  # A host such as mplug may already own the dependency and its backend settings.
  if(NOT TARGET libremidi::libremidi AND NOT TARGET libremidi)
    set(BUILD_SHARED_LIBS OFF)
    set(LIBREMIDI_EXAMPLES OFF)
    set(LIBREMIDI_TESTS OFF)
    if(WIN32)
      # Match mplug's WinMM backend without downloading WinRT packages.
      set(LIBREMIDI_NO_WINUWP ON)
      set(LIBREMIDI_NO_WINMIDI ON)
    endif()
    FetchContent_Declare(libremidi
      GIT_REPOSITORY https://github.com/celtera/libremidi.git
      GIT_TAG 34fbdfc6d4eb32fe5792bc310fa63aba7cdad4dd
      GIT_SUBMODULES ""
    )
    FetchContent_MakeAvailable(libremidi)
  endif()

  target_sources(mgfx PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/audio/mgfx_midi.cpp")
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_MIDI)
  if(MGFX_ENABLE_JS)
    target_sources(mgfx PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/js/mgfx_js_midi.cpp")
  endif()
  if(TARGET libremidi::libremidi)
    target_link_libraries(mgfx PRIVATE libremidi::libremidi)
  else()
    target_link_libraries(mgfx PRIVATE libremidi)
  endif()
endfunction()
