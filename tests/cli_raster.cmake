# cmake -DCLI=build/cli/mgfx -P tests/cli_raster.cmake
cmake_minimum_required(VERSION 3.20)
get_filename_component(CLI "${CLI}" ABSOLUTE)
string(RANDOM LENGTH 12 id)
set(work "${CMAKE_CURRENT_BINARY_DIR}/raster test ${id}")
file(MAKE_DIRECTORY "${work}")
# A hidden window would still need a working SDL video driver.
set(ENV{SDL_VIDEO_DRIVER} "mgfx-no-such-driver")
unset(ENV{DISPLAY})
unset(ENV{WAYLAND_DISPLAY})

function(check expected)
  execute_process(COMMAND "${CLI}" ${ARGN} WORKING_DIRECTORY "${work}" RESULT_VARIABLE status
    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 20)
  if(NOT "${status}" STREQUAL "${expected}")
    message(FATAL_ERROR "${ARGN} exited ${status}\n${stdout}\n${stderr}")
  endif()
  set(log "${stdout}" PARENT_SCOPE)
  set(errors "${stderr}" PARENT_SCOPE)
endfunction()

file(WRITE "${work}/dispatch.js" [=[
let first, second;
canvas.addEventListener('mousedown', event => {
    first = event;
    event.preventDefault();
});
canvas.addEventListener('mousedown', event => {
    second = event;
    if (!event.defaultPrevented) throw Error('lost cancellation between listeners');
});
const accepted = canvas.dispatchEvent({type: 'mousedown', clientX: 1, clientY: 2, button: 0});
if (accepted !== false || !(first instanceof MouseEvent) || first !== second)
    throw Error('expected one shared, cancelled mouse event');
]=])
check(0 run dispatch.js --backend raster)

file(WRITE "${work}/colour.js" "export const red = '#ff0000';")
# JavaScriptCore's C API evaluates a classic script without ES modules.
check(0 capabilities --json)
string(JSON engine GET "${log}" engine)
if(engine STREQUAL "jsc")
  file(WRITE "${work}/draw.js" "const red = '#ff0000';\n")
else()
  file(WRITE "${work}/draw.js" "import {red} from './colour.js';\n")
endif()
file(APPEND "${work}/draw.js" [=[
if (canvas.width !== 29 || window.innerHeight !== 17 || devicePixelRatio !== 1 ||
    canvas.getContext('2d') !== ctx || document.querySelector('canvas').getContext('2d') !== ctx ||
    navigator.gpu || canvas.getContext('webgpu')) throw Error('wrong canvas');
ctx.fillStyle = red;
ctx.fillRect(1, 1, 2, 2);
let x = 4, down = false, clicks = 0, wheel = 0, pressed = false, tick = false;
canvas.addEventListener('mousemove', e => x = e.clientX);
window.addEventListener('mousedown', e => down = e.button === 0);
canvas.addEventListener('mouseup', () => down = false);
canvas.addEventListener('click', () => clicks++);
canvas.addEventListener('wheel', e => wheel += e.deltaY);
canvas.addEventListener('keydown', e => pressed = e.key === 'ArrowRight');
canvas.addEventListener('keyup', () => pressed = false);
setTimeout(() => tick = true, 75);
function frame(t) {
    if (t !== performance.now()) throw Error('clock mismatch');
    ctx.fillStyle = '#00ff00';
    if (t === 0 && x === 4 && !tick) ctx.fillRect(x, 5, 1, 1);
    if (t === 50 && down && pressed && !tick) ctx.fillRect(x, 6, 1, 1);
    if (t === 100 && !down && !pressed && tick && clicks === 1 && wheel === -2)
        ctx.fillRect(x, 7, 1, 1);
    requestAnimationFrame(frame);
}
setOverlayRender(() => {
    overlayCtx.fillStyle = '#0000ff';
    overlayCtx.fillRect(0, 0, 1, 1);
});
requestAnimationFrame(frame);
]=])
file(WRITE "${work}/input.txt" [=[
# Events are delivered before the specified frame.
2 mousemove 12 6
2 mousedown 12 6 0
2 keydown ArrowRight

3 mousemove 20 7
3 mouseup 20 7 0
3 keyup ArrowRight
3 wheel 20 7 0 -2
]=])
set(options --backend raster --width 29 --height 17 --frames 3 --fps 20 --events input.txt)
check(0 run draw.js ${options} --screenshot full.png)
if(NOT log MATCHES "SCREENSHOT:.*full.png")
  message(FATAL_ERROR "Missing screenshot result: ${log}")
endif()
check(0 run draw.js ${options} --headless --screenshot-frame 1 --screenshot first.png)
check(0 run draw.js ${options} --region 10,5,7,5 --screenshot crop.png)
check(0 run draw.js ${options} --screenshot photo.jpg --quality 90)
check(0 compile draw.js --include colour.js --bundle-only -o draw.bundle)
file(RENAME "${work}/colour.js" "${work}/hidden.js")
check(0 run draw.bundle ${options} --screenshot bundle.png)

# Decode the actual files through Skia, including unpremultiplied RGBA and a
# non-contiguous crop. No external image tools or platform-specific goldens.
file(WRITE "${work}/verify.js" [=[
function image(path, w, h) {
    const img = loadImageData(path);
    if (!img || img.width !== w || img.height !== h) throw Error(path + ' dimensions');
    return (x, y, expected) => {
        const i = (y * w + x) * 4;
        const rgba = img.data.slice(i, i + 4).join(',');
        if (rgba !== expected) throw Error(path + ' at ' + x + ',' + y + ' got ' + rgba);
    };
}
for (const name of ['full.png', 'bundle.png']) {
    const pixel = image(name, 29, 17);
    pixel(0, 0, '0,0,255,255');
    pixel(1, 1, '255,0,0,255');
    pixel(4, 5, '0,255,0,255');
    pixel(12, 6, '0,255,0,255');
    pixel(20, 7, '0,255,0,255');
    pixel(28, 16, '0,0,0,0');
}
image('first.png', 29, 17)(12, 6, '0,0,0,0');
image('crop.png', 7, 5)(2, 1, '0,255,0,255');
image('photo.jpg', 29, 17);
console.log('verified pixels');
]=])
check(0 run verify.js --backend raster)
if(NOT log MATCHES "verified pixels")
  message(FATAL_ERROR "Pixel verification did not finish")
endif()

file(WRITE "${work}/widget.js" [=[
let activated = false;
const button = mgfx.root.createButton({x: 4, y: 4, width: 40, height: 24});
button.onValueChange = () => activated = true;
requestAnimationFrame(() => {
    if (activated) throw Error('early button press');
    requestAnimationFrame(t => {
        if (!activated || t !== performance.now()) throw Error('button or frame clock');
        console.log('button pressed');
    });
});
]=])
file(WRITE "${work}/button.txt" "2 mousedown 15 10 0\n2 mouseup 15 10 0\n")
check(0 run widget.js --backend raster --events button.txt --frames 2)
if(NOT log MATCHES "button pressed")
  message(FATAL_ERROR "Widget event did not reach the script")
endif()

file(WRITE "${work}/broken.js" "requestAnimationFrame(() => { throw Error('frame error'); });")
check(1 run broken.js --backend raster --screenshot broken.png)
if(EXISTS "${work}/broken.png" OR NOT errors MATCHES "frame error")
  message(FATAL_ERROR "Frame exception was not propagated: ${errors}")
endif()
file(WRITE "${work}/invalid.txt" "2 mousemove 1 1\n1 keydown x\n")
check(1 run verify.js --backend raster --frames 2 --events invalid.txt)
check(1 run verify.js --backend raster --events missing.txt)
check(1 run verify.js --backend raster --width -1)
check(1 run verify.js --backend raster --screenshot-frame 0 --screenshot zero.png)
check(1 run verify.js --backend raster --frames 2 --screenshot-frame 3)
check(1 run verify.js --backend raster --screenshot out.png --region 900,500,40,40)
check(1 run verify.js --backend raster --video test.mp4)
check(1 run verify.js --backend raster --screenshot missing/out.png)
check(1 run verify.js --events input.txt)
file(REMOVE_RECURSE "${work}")
message(STATUS "Windowless Canvas2D rendering and input passed")
