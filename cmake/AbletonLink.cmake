function(mgfx_enable_link)
  if(EMSCRIPTEN)
    message(FATAL_ERROR "MGFX_ENABLE_LINK requires a native build")
  endif()
  if(NOT TARGET Ableton::Link)
    # Load only the SDK interface target, excluding Link's examples and tests.
    FetchContent_Declare(ableton_link
      GIT_REPOSITORY https://github.com/Ableton/link.git
      GIT_TAG 5ba907ae027a8c2ec8824463e37296dcefc5e9be # Link-4.1.1
      GIT_SUBMODULES modules/asio-standalone
      SOURCE_SUBDIR cmake_include
    )
    FetchContent_MakeAvailable(ableton_link)
    include("${ableton_link_SOURCE_DIR}/AbletonLinkConfig.cmake")
  endif()
  target_link_libraries(mgfx PRIVATE Ableton::Link)
  target_compile_definitions(mgfx PUBLIC MGFX_HAS_LINK)
  if(WIN32)
    target_link_libraries(mgfx PRIVATE ws2_32 iphlpapi)
    set_property(SOURCE src/audio/mgfx_beat_clock.cpp APPEND PROPERTY
      COMPILE_DEFINITIONS _WIN32_WINNT=0x0A00 NOMINMAX)
  endif()
endfunction()
