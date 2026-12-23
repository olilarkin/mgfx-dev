# Exercise the native host after hiding all source files.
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
if(APPLE)
  set(ext .saver)
  check(1 "${CLI}" compile ${project} -o invalid.scr)
  check(1 "${CLI}" compile ${project} --screensaver --upx)
elseif(WIN32)
  set(ext .scr)
  check(1 "${CLI}" compile ${project} -o invalid.saver)
else()
  # Linux savers are plain executables, so --screensaver selects them.
  set(ext "")
  set(linux_saver --screensaver)
  check(1 "${CLI}" compile ${project} -o invalid.saver)
  check(1 "${CLI}" compile ${project} -o invalid.scr)
  check(1 "${CLI}" compile ${project} --screensaver --upx)
endif()
string(TOUPPER "${ext}" upper)
check(1 "${CLI}" compile ${project} ${linux_saver} --backend bogus -o invalid${ext})
check(0 "${CLI}" compile ${project} --screensaver --backend raster)
check(0 "${CLI}" compile ${project} ${linux_saver} -o "dist/Moving stripes${upper}")
if(WIN32 AND DEFINED ENV{MGFX_UPX} AND NOT "$ENV{MGFX_UPX}" STREQUAL "")
  check(0 "${CLI}" compile ${project} --screensaver --upx -o "dist/Packed stripes")
  set(packed TRUE)
endif()
if(APPLE)
  set(bundle "${work}/ribbons.saver")
  foreach(image thumbnail.png thumbnail@2x.png)
    if(NOT EXISTS "${bundle}/Contents/Resources/${image}")
      message(FATAL_ERROR "Missing ${image}")
    endif()
  endforeach()
  check(0 /usr/bin/codesign --verify --strict "${bundle}")
  check(0 "${CLI}" compile ${project} -o ribbons.saver --backend raster)
  check(1 "${CLI}" compile ribbons.saver/Contents/Resources/sketch/ribbons.js -o ribbons.saver)
  file(WRITE "${work}/broken.js" "throw Error('preview failed');")
  check(1 "${CLI}" compile broken.js -o ribbons.saver)
  check(0 /usr/bin/codesign --verify --strict "${bundle}")
elseif(WIN32)
  check(1 "${work}/ribbons${ext}" /p 0)
else()
  check(1 "${work}/ribbons" -window-id 0)
  check(1 "${work}/ribbons" -root -window)
  check(0 "${work}/ribbons" --help)
endif()
file(RENAME "${work}/src" "${work}/hidden")
if(NOT WIN32 AND NOT APPLE AND "$ENV{DISPLAY}" STREQUAL "")
  file(REMOVE_RECURSE "${work}")
  message(STATUS "Linux screen saver packaging passed. Set DISPLAY to test X11 previews")
  return()
endif()
check(0 "${PREVIEW}" "${work}/ribbons${ext}")
if(APPLE)
  # The legacy macOS host can switch GPU sketches without unloading the first bundle.
  file(WRITE "${work}/waves.js" [=[
const shader = new RuntimeShader(`
    uniform float2 iResolution;
    uniform float iTime;
    half4 main(float2 p) {
        float2 uv = p / iResolution;
        float3 c = 0.5 + 0.5 * cos(iTime * 3.0 + uv.xyx * 12.0 + float3(0, 2, 4));
        return half4(half3(c), 1);
    }
`);
if (!shader.isValid) throw Error('shader did not compile');
function frame(ms) {
    shader.setUniform('iResolution', canvas.width, canvas.height);
    shader.setUniform('iTime', ms / 1000);
    shader.drawFullscreen();
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
]=])
  check(0 "${CLI}" compile waves.js --screensaver)
  check(0 "${PREVIEW}" --switch "${work}/dist/Moving stripes${upper}" "${work}/waves.saver")
else()
  check(0 "${PREVIEW}" "${work}/dist/Moving stripes${upper}")
endif()
if(packed)
  check(0 "${PREVIEW}" "${work}/dist/Packed stripes.scr")
endif()
file(REMOVE_RECURSE "${work}")
message(STATUS "Standalone CLI screen saver previews passed")
