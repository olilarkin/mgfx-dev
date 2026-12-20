# Windows interactive test. The preview harness runs only the copied .scr in a fresh directory.
cmake_minimum_required(VERSION 3.20)
get_filename_component(CLI "${CLI}" ABSOLUTE)
get_filename_component(PREVIEW "${PREVIEW}" ABSOLUTE)
string(RANDOM LENGTH 12 id)
set(work "${CMAKE_CURRENT_BINARY_DIR}/cli saver ${id}")
file(MAKE_DIRECTORY "${work}/src/art")
file(WRITE "${work}/src/art/colour.txt" "#ff8030")
file(WRITE "${work}/src/paint.js" "export const background = '#102030';")
file(WRITE "${work}/src/ribbons.js" [=[
import { background } from './paint.js';
if (typeof setImGuiRender === 'function')
    setImGuiRender(() => { throw Error('unexpected ImGui frame in screen saver'); });
const colour = _assetDecode(_assetRead('res://art/colour.txt').data);
if (colour !== '#ff8030') throw Error('missing colour');
function frame(ms) {
    ctx.fillStyle = background;
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.fillStyle = colour;
    ctx.fillRect((ms / 2) % canvas.width, 0, canvas.width / 3, canvas.height);
    ctx.fillText('MGFX', 10, 25);
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
]=])

function(check expected)
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${work}" RESULT_VARIABLE status
    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 120)
  if(NOT "${status}" STREQUAL "${expected}")
    message(FATAL_ERROR "${ARGN} exited ${status}\n${stdout}\n${stderr}")
  endif()
endfunction()

set(project src/ribbons.js --root src --include src/art)
check(1 "${CLI}" compile ${project} --bundle-only --screensaver)
check(1 "${CLI}" compile ${project} --backend gpu)
check(1 "${CLI}" compile ${project} --backend bogus -o invalid.scr)
check(0 "${CLI}" compile ${project} --screensaver --backend raster)
check(0 "${CLI}" compile ${project} -o "dist/Moving stripes.SCR")
if(DEFINED ENV{MGFX_UPX} AND NOT "$ENV{MGFX_UPX}" STREQUAL "")
  check(0 "${CLI}" compile ${project} --screensaver --upx -o "dist/Packed stripes")
  set(packed TRUE)
endif()
file(RENAME "${work}/src" "${work}/hidden")
check(1 "${work}/ribbons.scr" /p 0)
check(0 "${PREVIEW}" "${work}/ribbons.scr")
check(0 "${PREVIEW}" "${work}/dist/Moving stripes.SCR")
if(packed)
  check(0 "${PREVIEW}" "${work}/dist/Packed stripes.scr")
endif()
file(REMOVE_RECURSE "${work}")
message(STATUS "Standalone CLI screen saver previews passed")
