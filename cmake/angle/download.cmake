# Check out the parts of ANGLE that FetchANGLE.cmake compiles.
# cmake -DGIT=<git> -DCOMMIT=<hash> -DDIR=<destination> -P download.cmake
function(git)
  execute_process(COMMAND "${GIT}" ${ARGN} WORKING_DIRECTORY "${DIR}" RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "ANGLE: git ${ARGV0} failed")
  endif()
endfunction()

file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")
git(init -q)
git(remote add origin https://github.com/google/angle.git)
git(sparse-checkout set --no-cone /include/ /src/ !/src/tests/ /LICENSE)
git(fetch -q --depth 1 --filter=blob:none origin ${COMMIT})
git(-c advice.detachedHead=false checkout -q ${COMMIT})
