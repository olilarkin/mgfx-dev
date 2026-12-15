# Desktop video playback

Enable `MGFX_ENABLE_VIDEO` to play local movies with synchronized audio on desktop
Graphite builds. The option defaults to off. It defines `MGFX_HAS_VIDEO` for
consumers and installs `mgfx/mgfx_video.h`. Camera capture, the audio player,
JavaScript and recording are independent options.

## Build and run

Install the libmpv development package with software rendering support
(`mpv/client.h`, `mpv/render.h` and the link library). Use a system installation
or set the environment variable `MPV_ROOT` to the SDK directory. CMake also
accepts explicit `MPV_INCLUDE_DIR` and `MPV_LIBRARY` paths.

```sh
brew install mpv            # macOS (Homebrew)
sudo apt install libmpv-dev # Debian and Ubuntu
```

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

On Windows, use an import library compatible with the linker. The
[mpv-dev x86_64 archives](https://github.com/shinchiro/mpv-winbuild-cmake/releases)
supply a GNU import library usable with lld-link. Put the matching
`libmpv-2.dll` beside the executable or on PATH. Linking MGFX statically
still requires the runtime when linking against shared libmpv. Check the
[license of the specific mpv build and its dependencies](https://github.com/mpv-player/mpv/blob/master/Copyright)
before distributing it. MGFX does not download or bundle them.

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

The private implementation uses FFmpeg through libmpv, which owns the playback
clock, decoding, audio output, seeking and looping. This keeps one implementation
across desktop platforms. Direct FFmpeg would require an audio queue and clock,
frame scheduling and seek flushing. Apple's
[AVPlayerItemVideoOutput](https://developer.apple.com/documentation/avfoundation/avplayeritemvideooutput)
and Windows [Media Foundation Source Reader](https://learn.microsoft.com/en-us/windows/win32/medfound/source-reader)
are alternatives for platform-specific implementations.

The [software render API](https://github.com/mpv-player/mpv/blob/master/include/mpv/render.h)
writes into Skia-owned CPU memory. Conversion and GPU upload can be expensive
for high resolutions. Audio goes directly to libmpv's output device and bypasses
the MGFX audio graph. Supported codecs depend on the installed build. Use
trusted local media. This API has no streaming, virtual resource or web backend.
