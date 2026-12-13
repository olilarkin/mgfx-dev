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
