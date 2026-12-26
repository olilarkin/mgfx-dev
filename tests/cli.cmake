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
    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 120)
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
check(1 "${CLI}" compile ${project} --upx --bundle-only)
if(WIN32)
  # A failed tool lookup must leave an existing executable intact.
  file(SHA256 "${work}/dist/my game.exe" original)
  set(upx "$ENV{MGFX_UPX}")
  set(ENV{MGFX_UPX} "${work}/missing upx.exe")
  check(1 "${CLI}" compile ${project} --upx -o "dist/my game.exe")
  file(SHA256 "${work}/dist/my game.exe" preserved)
  if(NOT original STREQUAL preserved)
    message(FATAL_ERROR "UPX failure replaced an existing executable")
  endif()
  set(ENV{MGFX_UPX} "${upx}")
  if(upx)
    check(0 "${CLI}" compile ${project} --upx -q -o "dist/packed game.exe")
    if(NOT log STREQUAL "")
      message(FATAL_ERROR "Quiet compilation printed tool output: ${log}")
    endif()
    file(SIZE "${work}/dist/my game.exe" before)
    file(SIZE "${work}/dist/packed game.exe" after)
    if(after GREATER_EQUAL before)
      message(FATAL_ERROR "UPX did not reduce the executable size")
    endif()
  endif()
endif()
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
if(WIN32 AND upx)
  render(packed "${work}/dist/packed game.exe")
  if(NOT source STREQUAL packed)
    message(FATAL_ERROR "UPX executable rendered different pixels")
  endif()
endif()
if(NOT source STREQUAL bundle OR NOT source STREQUAL app)
  message(FATAL_ERROR "Rendered images differ")
endif()

# Model the shared nodes module used by Three.js r188, without downloading npm
# dependencies. A bundled copy must work even after the source tree is moved.
set(three "${work}/three/node_modules/three/build")
file(MAKE_DIRECTORY "${three}")
file(WRITE "${three}/three.core.js" "export const core = {};")
file(WRITE "${three}/three.nodes.js" "export { core } from './three.core.js'; export const nodes = {};")
file(WRITE "${three}/three.webgpu.js" "export { core } from './three.core.js'; export { nodes } from './three.nodes.js';")
file(WRITE "${three}/three.tsl.js" "export { core, nodes } from './three.nodes.js';")
file(WRITE "${work}/three/main.js" [=[
import * as gpu from 'three/webgpu';
import * as tsl from 'three/tsl';
if (gpu.core !== tsl.core || gpu.nodes !== tsl.nodes) throw Error('Duplicate Three.js modules');
console.log('Shared Three.js modules');
]=])
check(0 "${CLI}" compile three/main.js --root three --bundle-only -o dist/three.bundle)
file(RENAME "${work}/three" "${work}/three-hidden")
check(0 "${CLI}" run dist/three.bundle ${options} --diagnostics=json)
if(NOT log MATCHES "Shared Three.js modules")
  message(FATAL_ERROR "Failed to resolve Three.js modules in bundle: ${log}")
endif()

check(0 "${CLI}" run "${CMAKE_CURRENT_LIST_DIR}/webgpu_attachments.js" --headless --frames 10 --diagnostics=json)
if(NOT log MATCHES "WebGPU attachment tests passed")
  message(FATAL_ERROR "WebGPU attachment tests did not complete: ${log}")
endif()

check(0 "${CLI}" run "${CMAKE_CURRENT_LIST_DIR}/gaussian_splat.js" --headless --frames 15 --diagnostics=json)
if(NOT log MATCHES "Gaussian splat tests passed")
  message(FATAL_ERROR "Gaussian splat tests did not complete: ${log}")
endif()

check(0 "${CLI}" run "${CMAKE_CURRENT_LIST_DIR}/webgpu_targets.js" --headless --frames 10 --diagnostics=json)
if(NOT log MATCHES "WebGPU color targets passed")
  message(FATAL_ERROR "WebGPU color target tests did not complete: ${log}")
endif()

check(0 "${CLI}" run "${CMAKE_CURRENT_LIST_DIR}/webgpu_shader_module.js" --headless --frames 10 --diagnostics=json)
if(NOT log MATCHES "WebGPU shader module tests passed")
  message(FATAL_ERROR "WebGPU shader module tests did not complete: ${log}")
endif()

check(0 "${CLI}" run "${CMAKE_CURRENT_LIST_DIR}/webgpu_error_scopes.js" --headless --frames 10 --diagnostics=json)
if(NOT log MATCHES "WebGPU error scopes passed")
  message(FATAL_ERROR "WebGPU scope promises did not complete: ${log}")
endif()

if(WEBGL)
  # Multiple document elements can still use the shared WebGL drawing buffer.
  file(WRITE "${work}/gl-canvases.js" [=[
const a = document.createElement("canvas");
const b = document.createElementNS(null, "canvas");
if (!a.getContext("webgl2") || !b.getContext("webgl2")) throw Error("Missing WebGL context");
]=])
  check(0 "${CLI}" run gl-canvases.js ${options} --diagnostics=json)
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
