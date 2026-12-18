# Video playback

Enable `MGFX_ENABLE_VIDEO` to play local movies with synchronized audio on
macOS, iOS, Windows and Linux Graphite builds. The option defaults to off. It
defines `MGFX_HAS_VIDEO` for consumers and installs `mgfx/mgfx_video.h`. Camera
capture, the audio player, JavaScript and recording are independent options.

`MGFX_VIDEO_BACKEND` chooses the implementation behind `mgfx::VideoPlayer`:

| Backend | Default on | Needs |
|---------|-----------|-------|
| `avfoundation` | macOS, iOS | Nothing: system frameworks |
| `mpv` | Windows, Linux | libmpv (also selectable on macOS) |

## Build and run

On macOS no extra packages are needed:

```sh
make release VIDEO=1
./build/release/video_demo --loop movie.mp4
```

The build folder keeps the option on for later `make release` runs, like `CAMERA=1`
and `WEBGL=1`. Configure with `-DMGFX_ENABLE_VIDEO=OFF` to turn it off again.
With CMake, configure with `-DMGFX_ENABLE_VIDEO=ON` and build `video_demo`.
Space toggles playback, J and L seek five seconds, and 0 rewinds. Use
`--mute` for silent playback. With `MGFX_BUILD_TESTS=ON`, build `video_test`
and run `ctest -R "^video$" --output-on-failure` in the build directory.

### libmpv (Windows, Linux, optional on macOS)

Install the libmpv development package with software rendering support
(`mpv/client.h`, `mpv/render.h` and the link library). Use a system installation
or set the environment variable `MPV_ROOT` to the SDK directory. CMake also
accepts explicit `MPV_INCLUDE_DIR` and `MPV_LIBRARY` paths.

```sh
sudo apt install libmpv-dev # Debian and Ubuntu
brew install mpv            # macOS, with -DMGFX_VIDEO_BACKEND=mpv
```

On Windows, use an import library compatible with the linker. The
[mpv-dev x86_64 archives](https://github.com/shinchiro/mpv-winbuild-cmake/releases)
supply a GNU import library usable with lld-link. Put the matching
`libmpv-2.dll` beside the executable or on PATH. Linking MGFX statically
still requires the runtime when linking against shared libmpv. Check the
[license of the specific mpv build and its dependencies](https://github.com/mpv-player/mpv/blob/master/Copyright)
before distributing it. The Windows CLI workflow downloads a pinned SDK and
embeds the DLL in the executable. Other builds use the supplied installation.

### JavaScript and TypeScript

The [CI CLI](../cli/README.md) exposes the native player as `VideoPlayer`.
Paths are relative to the script directory. Include movies explicitly with
`mgfx compile main.js --include movie.mp4` when packaging a sketch.

```js
const movie = new VideoPlayer();
if (!movie.open("movie.mp4")) throw Error(movie.error);
movie.setLooping(true);
function draw() {
    movie.update();
    if (movie.error) throw Error(movie.error);
    if (movie.frame.complete) ctx.drawImage(movie.frame, 0, 0);
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

`open(path, false)` starts paused. Call `update()` each frame to poll for
decoded pixels, including while paused. Use `play()`, `pause()`, `seek(seconds)`,
`setVolume(0.5)` and `close()` for transport and cleanup. Playback follows
the media clock independently of the raster renderer's simulated frame times.

### iOS

`make ios-release VIDEO=1` (or `ios-simulator-release`) builds `libmgfx.a` with
the AVFoundation backend; link the app with `AVFoundation` and `CoreMedia`.
Movies recorded in portrait on a phone come out upright. iOS mutes playback
with the Ring/Silent switch unless the app sets an `AVAudioSession` category
such as `AVAudioSessionCategoryPlayback`; MGFX leaves the session to the app.

To run the test in the simulator, configure with the simulator toolchain,
`-DMGFX_ENABLE_VIDEO=ON -DMGFX_BUILD_TESTS=ON`, build `video_test`, boot a
simulator and run the bundle's executable:

```sh
xcrun simctl boot "iPhone 17"
xcrun simctl spawn booted build/<dir>/video_test.app/video_test
```

## Drawing frames

```cpp
#include <iostream>
#include <mgfx/mgfx_video.h>
#include <mgfx/mgfx_canvas.h>

// Keep the player alive throughout playback.
mgfx::VideoPlayer player;
if (!player.open("movie.mp4")) {
    std::cerr << player.error() << '\\n';
    return 1;
}
player.setLooping(true);

window->setSkiaRenderCallback([&](SkCanvas* skia) {
    player.update();
    mgfx::Canvas2D canvas(skia);
    if (auto* image = player.frame())
        canvas.drawImage(image, 0, 0, 640, 360);
});
```

Use one thread for the player, including transport controls and destruction.
The AVFoundation backend relies on the main thread's run loop, which
`Context::run()`, a UIKit app and a plugin host all run; a command-line tool
that blocks the main thread must run it itself (`CFRunLoopRunInMode`).
Opening starts an asynchronous load. Check `error()` after `update()` for
decode errors. Call `update()` each frame even when paused. The player
retains the last frame between updates and at EOF. Use `sk_ref_sp(player.frame())`
to keep a snapshot across updates. Open with `autoplay=false` to preview a
frame or set volume before starting playback. Set volume and looping after
each open. Seek, position and duration use seconds. See
[video_demo](../examples/video) for aspect-preserving drawing.

## Backend choice

[SDL3 camera](https://wiki.libsdl.org/SDL3/CategoryCamera) supplies device
frames. SDL's [movie example](https://github.com/libsdl-org/SDL/blob/main/test/testffmpeg.c)
uses FFmpeg for demuxing and decoding. [Skottie](https://skia.org/docs/user/modules/skottie/)
plays Lottie animations. MGFX's pinned Skia package has no movie player API.

On Apple platforms the player uses `AVPlayer` with
[AVPlayerItemVideoOutput](https://developer.apple.com/documentation/avfoundation/avplayeritemvideooutput):
hardware decoding, nothing to bundle or license, and it works on iOS, where
libmpv has no official build and its GPL default does not suit the App Store.
Frames arrive as BGRA `CVPixelBuffer`s that the `SkImage` shares without a CPU
copy; the buffers are IOSurface-backed, so a later version could hand them to
the GPU directly.

Elsewhere the private implementation uses FFmpeg through libmpv, which owns the
playback clock, decoding, audio output, seeking and looping. Direct FFmpeg would
require an audio queue and clock, frame scheduling and seek flushing. Windows
[Media Foundation Source Reader](https://learn.microsoft.com/en-us/windows/win32/medfound/source-reader)
is an alternative for a platform-specific implementation there. The
[software render API](https://github.com/mpv-player/mpv/blob/master/include/mpv/render.h)
writes into Skia-owned CPU memory; conversion and GPU upload can be expensive
for high resolutions.

With either backend, audio goes directly to the system output and bypasses the
MGFX audio graph. Supported codecs depend on the platform or the installed
libmpv build. Use trusted local media. This API has no streaming, virtual
resource or web backend.
