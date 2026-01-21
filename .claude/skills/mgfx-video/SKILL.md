# mgfx-video Skill

Use this skill when the user asks about recording video, video output, animation capture, or offline rendering.

## Offline Video Recording

Record high-quality videos offline by capturing framebuffers and piping them to ffmpeg. Videos are recorded without ImGui overlays for clean output.

**Requirements:**
- `ffmpeg` must be installed and in PATH
- Use `--frames` to specify recording duration

**Basic usage:**

```bash
# Record 5 seconds at 60fps (300 frames)
./build/release/shader_demo --video /tmp/output.mp4 --frames 300

# Record at custom frame rate
./build/release/canvas_demo --video /tmp/anim.mp4 --fps 30 --frames 150

# Output includes VIDEO:/path/to/file.mp4 for parsing
# Parse with: grep "^VIDEO:" | sed 's/VIDEO://'
```

**CLI options for video recording:**

| Option | Description |
|--------|-------------|
| `-v, --video <path>` | Output video path (.mp4, .webm, .mkv) |
| `--fps <n>` | Frame rate (default: 60) |
| `--codec <codec>` | Video codec (e.g., libx264, libx265, libvpx-vp9) |
| `--bitrate <kbps>` | Video bitrate in kbps (0 = auto/CRF mode) |
| `--pix-fmt <fmt>` | Output pixel format (default: yuv420p) |

**Codec auto-detection:**

| Extension | Default Codec |
|-----------|---------------|
| `.mp4`, `.m4v`, `.mkv`, `.mov` | libx264 |
| `.webm` | libvpx-vp9 |

**Examples:**

```bash
# High quality H.264 video
./build/release/lygia_demo --video /tmp/demo.mp4 --frames 600

# WebM for web compatibility
./build/release/shader_demo --video /tmp/demo.webm --fps 30 --frames 300

# Custom codec and bitrate
./build/release/canvas_demo --video /tmp/demo.mp4 --codec libx265 --bitrate 5000 --frames 300

# Specific window size for video
./build/release/triangle_demo --video /tmp/demo.mp4 -w 1920 --height 1080 --frames 600
```

**Notes:**
- Videos are recorded at the window's framebuffer resolution (respects HiDPI/Retina)
- ImGui is automatically disabled during recording for clean output
- Recording stops when `--frames` count is reached or app exits
- Uses CRF 18 for H.264/H.265 quality (visually lossless) when bitrate is not specified
- ffmpeg stderr is suppressed in release builds (visible in debug builds)

## How Offline Rendering Works

Video recording uses **true offline rendering** - frames are rendered as fast as the GPU can produce them, not locked to the display's refresh rate.

**Architecture:**

```
┌─────────────────┐     ┌──────────────┐     ┌─────────────┐
│  GPU Renders    │────▶│  Framebuffer │────▶│   ffmpeg    │
│  (no vsync)     │     │   Capture    │     │   (stdin)   │
└─────────────────┘     └──────────────┘     └─────────────┘
         │                                          │
         │ as fast as possible                      │
         ▼                                          ▼
   Window::setSkipPresent(true)              Output .mp4/.webm
```

**Key mechanisms:**

1. **Vsync disabled** - `wgpuSurfacePresent()` is skipped during recording, so frames render without waiting for display refresh
2. **Deterministic capture** - Every frame is captured via `PostRenderCallback` before (skipped) present
3. **Direct pipe to ffmpeg** - Raw BGRA pixels are written to ffmpeg's stdin, no intermediate files

## Frame Rate and Timing

The `--fps` flag controls the **output video's playback rate**, not the rendering speed:

| What | Behavior |
|------|----------|
| **Rendering** | As fast as GPU allows (typically 80-200+ fps) |
| **Frame capture** | Every rendered frame is captured |
| **`--fps` flag** | Sets ffmpeg's input/output frame rate |
| **Video duration** | `frames ÷ fps` seconds |

**Calculating recording parameters:**

```bash
# For a 5-second video:
# At 60fps:  --frames 300  --fps 60   (5 seconds, standard)
# At 30fps:  --frames 150  --fps 30   (5 seconds, cinematic)
# At 120fps: --frames 600  --fps 120  (5 seconds, smooth)

# For a 10-second video at 60fps:
# --frames 600 --fps 60
```

## High Frame Rate Recording (120fps+)

Record at frame rates higher than your display's refresh rate:

```bash
# 120fps for smooth slow-motion or high-refresh displays
./build/release/js_canvas_demo scripts/kaleidoscope.js \
    --video /tmp/smooth.mp4 --fps 120 --frames 600

# 240fps for extreme slow-motion (plays back at 4x slow-mo on 60fps display)
./build/release/shader_demo \
    --video /tmp/slowmo.mp4 --fps 240 --frames 1200
```

**Performance example (Apple M1):**

| Frames | FPS | Duration | Render Time | Speed |
|--------|-----|----------|-------------|-------|
| 300 | 60 | 5s | ~4.8s | 1.04x realtime |
| 600 | 120 | 5s | ~7.0s | 0.71x realtime |
| 1200 | 240 | 5s | ~14s | 0.36x realtime |

## Resolution and HiDPI

Videos are recorded at the **framebuffer resolution**, which respects HiDPI/Retina scaling:

| Window Size | Display | Framebuffer | Video Resolution |
|-------------|---------|-------------|------------------|
| 800×600 | Standard | 800×600 | 800×600 |
| 800×600 | Retina 2× | 1600×1200 | 1600×1200 |
| 1920×1080 | Retina 2× | 3840×2160 | 3840×2160 (4K) |

**Control resolution explicitly:**

```bash
# Force specific window size (framebuffer will be 2x on Retina)
./build/release/shader_demo --video /tmp/hd.mp4 -w 1920 --height 1080 --frames 300

# For exact 1080p on Retina, use half the logical size
./build/release/shader_demo --video /tmp/1080p.mp4 -w 960 --height 540 --frames 300
```

### HiDPI Playback Size Issue

On Retina displays, videos are recorded at **framebuffer resolution** (2× the window size), so a 600×600 window produces a 1200×1200 video. QuickTime displays this at 1:1 pixel mapping, making the video appear **double the intended size**.

**Solutions:**

1. **Record at logical resolution** - Use half the window size:
   ```bash
   # Want 600×600 video on Retina? Use 300×300 window
   ./build/release/js_canvas_demo script.js --video /tmp/out.mp4 -w 300 --height 300 --frames 300
   ```
   Downside: Window is small during recording.

2. **Scale down after recording** - Record at full Retina quality, then scale:
   ```bash
   # Record at Retina resolution (1200×1200 from 600×600 window)
   ./build/release/js_canvas_demo script.js --video /tmp/retina.mp4 -w 600 --height 600 --frames 300

   # Scale down with high-quality Lanczos filter
   ffmpeg -i /tmp/retina.mp4 -vf scale=600:600:flags=lanczos -c:v libx264 -crf 18 -pix_fmt yuv444p /tmp/final.mp4
   ```
   This preserves the anti-aliasing benefits of Retina rendering while producing a video that plays at the correct size.

**Recommendation:** For best quality at correct playback size, record at full Retina resolution then scale down. The high-resolution source produces better anti-aliased edges in the final output.

## Codec and Quality Options

**H.264 (libx264)** - Best compatibility:
```bash
# Default quality (CRF 18, visually lossless)
--video output.mp4

# Lower quality, smaller file (CRF is inverse: higher = worse)
--video output.mp4 --bitrate 2000

# Highest quality
--video output.mp4 --bitrate 10000
```

**H.265/HEVC (libx265)** - Better compression, less compatible:
```bash
--video output.mp4 --codec libx265 --bitrate 3000
```

**VP9 (libvpx-vp9)** - Web/WebM format:
```bash
--video output.webm  # Auto-selects VP9
# or explicitly:
--video output.mkv --codec libvpx-vp9
```

## Best Quality for Procedural Graphics

For procedural/computer-generated graphics (sharp edges, solid colors, UI elements), the default `yuv420p` pixel format discards 75% of color information, causing **color fringing** on sharp edges.

**Use full chroma for procedural graphics:**

```bash
# H.264 with full 4:4:4 chroma - preserves sharp color edges
./build/release/js_canvas_demo script.js --video /tmp/output.mp4 --pix-fmt yuv444p --frames 300
```

**Comparison:**

| Pixel Format | Chroma | Edge Quality | File Size | Compatibility |
|--------------|--------|--------------|-----------|---------------|
| `yuv420p` (default) | 4:2:0 | Color fringing on edges | Smallest | Universal |
| `yuv444p` | 4:4:4 | Sharp, accurate colors | ~1.5× | Most players |

For natural video (camera footage), `yuv420p` is fine. For procedural graphics, `yuv444p` is recommended.

## Integration with Animation Time

For time-based animations, the shader/script receives incrementing time values each frame. At 120fps, you get twice as many time samples as 60fps, resulting in smoother motion:

```javascript
// In JS canvas scripts, requestAnimationFrame is called each frame
// Time advances based on frame count, not wall-clock time
function draw(time) {
    // time increases each frame regardless of actual render speed
    const angle = time * 0.001;
    // ...
}
```

## Programmatic Video Recording

Use the `VideoRecorder` class directly for custom recording logic:

```cpp
#include "example_app.h"

mgfx::VideoRecorder recorder;
mgfx::VideoRecorder::Settings settings;
settings.outputPath = "/tmp/custom.mp4";
settings.width = 1920;
settings.height = 1080;
settings.fps = 60;
settings.codec = "libx264";

recorder.start(settings);

// In your render loop:
window->setPostRenderCallback([&](WGPUTexture texture, int w, int h) {
    // Capture and write frame...
    recorder.writeFrame(pixels, w, h, rowBytes);
});

// When done:
recorder.stop();
```

## Troubleshooting

**"Failed to start ffmpeg"**
- Ensure ffmpeg is installed: `which ffmpeg`
- Check it's in PATH: `ffmpeg -version`

**Video plays too fast/slow**
- The `--fps` flag must match your intended playback rate
- Duration = frames ÷ fps

**Choppy video**
- This shouldn't happen with offline rendering (every frame is captured)
- Check if ffmpeg is the bottleneck (try `--codec libx264 --preset ultrafast`)

**Large file sizes**
- Use `--bitrate` to limit bitrate: `--bitrate 2000` (2 Mbps)
- Try H.265: `--codec libx265` (50% smaller, same quality)

**Colors look wrong**
- Default pixel format `yuv420p` is most compatible
- For exact colors: `--pix-fmt yuv444p` (larger files, less compatible)
