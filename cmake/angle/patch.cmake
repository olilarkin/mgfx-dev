# Let Metal pbuffers be as large as Metal textures. ANGLE stops at 4096, which is
# less than the width of a Retina window on a large display.
# cmake -DDIR=<ANGLE sources> -P patch.cmake. Does nothing to patched sources.
set(file "${DIR}/src/libANGLE/renderer/metal/DisplayMtl.mm")
file(READ "${file}" before)
string(REGEX REPLACE "(config\\.maxPBuffer(Width|Height) +=) 4096;" "\\1 16384;" after "${before}")
string(REGEX REPLACE "(config\\.maxPBufferPixels +=) 4096 \\* 4096;" "\\1 16384 * 16384;" after "${after}")
string(REGEX MATCHALL "config\\.maxPBuffer[A-Za-z]+ += 16384( \\* 16384)?" limits "${after}")
list(LENGTH limits count)
if(NOT count EQUAL 3)
  message(FATAL_ERROR "ANGLE: the pbuffer limits in DisplayMtl.mm have changed, update patch.cmake")
endif()
if(NOT after STREQUAL before)
  file(WRITE "${file}" "${after}")
endif()

# Mesa reports 4096 as the EGL pbuffer limit, which ANGLE's EGL backend (Linux)
# passes on, but it creates larger pbuffers. Let ANGLE ask for up to 16384: a
# driver that cannot make one fails eglCreatePbufferSurface instead.
set(file "${DIR}/src/libANGLE/renderer/gl/egl/DisplayEGL.cpp")
file(READ "${file}" before)
set(anchor "        getConfigAttrib(eglConfig, EGL_MAX_PBUFFER_PIXELS, &config.maxPBufferPixels);\n")
set(raise "        config.maxPBufferWidth = std::max<EGLint>(config.maxPBufferWidth, 16384); // MGFX\n        config.maxPBufferHeight = std::max<EGLint>(config.maxPBufferHeight, 16384); // MGFX\n")
string(FIND "${before}" "${anchor}" at)
if(at EQUAL -1)
  message(FATAL_ERROR "ANGLE: the pbuffer limits in DisplayEGL.cpp have changed, update patch.cmake")
endif()
string(FIND "${before}" "// MGFX" patched)
if(patched EQUAL -1)
  string(REPLACE "${anchor}" "${anchor}${raise}" after "${before}")
  file(WRITE "${file}" "${after}")
endif()
