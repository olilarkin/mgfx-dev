# Run with cmake -DCLI=/path/to/mgfx -P tests/cli.cmake
cmake_minimum_required(VERSION 3.20)
get_filename_component(CLI "${CLI}" ABSOLUTE)
get_filename_component(suffix "${CLI}" LAST_EXT)
string(RANDOM LENGTH 12 id)
set(work "${CMAKE_CURRENT_BINARY_DIR}/cli test ${id}")
file(MAKE_DIRECTORY "${work}/src/lib" "${work}/src/art" "${work}/dist")
file(WRITE "${work}/src/main.js" [=[
import { colour } from "./lib/index.js";
SVGImage.load("art/mark.svg").then(() => console.log("loaded", colour));
requestAnimationFrame(() => {
    ctx.fillStyle = colour;
    ctx.fillRect(0, 0, 128, 128);
    ctx.fillStyle = "black";
    ctx.fillText("MGFX", 10, 30);
});
]=])
file(WRITE "${work}/src/lib/index.js" "export { colour } from './colour.js';")
file(WRITE "${work}/src/lib/colour.js" "export const colour = 'orange';")
file(WRITE "${work}/src/art/mark.svg" [=[<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><circle r="5"/></svg>]=])
file(WRITE "${work}/src/empty" "")
file(WRITE "${work}/outside.js" "throw Error('outside');")
file(WRITE "${work}/broken.js" "import './absent.js';")
file(WRITE "${work}/invalid.bundle" "invalid data")

function(check expected)
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${work}" RESULT_VARIABLE status
    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 30)
  if(NOT "${status}" STREQUAL "${expected}")
    message(FATAL_ERROR "${ARGN} exited ${status}\n${stdout}\n${stderr}")
  endif()
  set(log "${stdout}" PARENT_SCOPE)
endfunction()

check(1 "${CLI}" compile broken.js --bundle-only)
check(1 "${CLI}" compile src/main.js --root src --include outside.js --bundle-only)
check(1 "${CLI}" compile src/main.js --bundle-only -o src/main.js)
check(1 "${CLI}" run invalid.bundle --headless --frames 2)
check(1 "${CLI}" run src/main.js --invalid-option --headless --frames 2)
set(project src/main.js --root src --include src/art --include src/empty)
check(0 "${CLI}" compile ${project} --bundle-only --output dist/game.bundle)
check(0 "${CLI}" compile ${project} --out "dist/my game")
set(options --headless --frames 2 --width 128 --height 128)
function(render name)
  check(0 ${ARGN} ${options} --screenshot "${name}.png")
  if(NOT log MATCHES "loaded orange")
    message(FATAL_ERROR "Failed to load module or SVG in ${name}: ${log}")
  endif()
  file(SHA256 "${work}/${name}.png" hash)
  set(${name} "${hash}" PARENT_SCOPE)
endfunction()
render(source "${CLI}" run src/main.js)
file(RENAME "${work}/src" "${work}/hidden")
render(bundle "${CLI}" run dist/game.bundle)
render(app "${work}/dist/my game${suffix}")
if(NOT source STREQUAL bundle OR NOT source STREQUAL app)
  message(FATAL_ERROR "Rendered images differ")
endif()
if(WIN32 AND WEBGL)
  # Exercise the delay loader and catch accidental linkage to desktop GL.
  file(WRITE "${work}/gl.js" [=[
const gl = canvas.getContext("webgl2");
gl.clearColor(1, 0, 0, 1);
gl.clear(gl.COLOR_BUFFER_BIT);
const pixel = new Uint8Array(4);
gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
if (pixel[0] !== 255 || gl.getError() !== gl.NO_ERROR) throw Error("WebGL readback failed");
]=])
  check(0 "${CLI}" run gl.js ${options})
  check(0 "${CLI}" compile gl.js -o dist/gl)
  check(0 "${work}/dist/gl.exe" ${options})
endif()
file(REMOVE_RECURSE "${work}")
message(STATUS "CLI bundle and standalone rendering passed")
