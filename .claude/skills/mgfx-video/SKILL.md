---
name: mgfx-video
description: Record MGFX apps to video offline by piping frames to ffmpeg. Use for exporting animations, the --video option, codec and quality choices, frame rates, or Retina scaling of recordings.
---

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
mgfx run sketch.js --video /tmp/output.mp4 --frames 300

# Record at custom frame rate
mgfx run sketch.js --video /tmp/anim.mp4 --fps 30 --frames 150

# Output includes VIDEO:/path/to/file.mp4 for parsing
# Parse with: grep "^VIDEO:" | sed 's/VIDEO://'
```

**CLI options for video recording:**

These are options of `mgfx run`. In a C++ app, set the matching fields of `mgfx::RunOptions`
(see Programmatic Video Recording below).

| Option | Description |
|--------|-------------|
| `-v, --video <path>` | Output video path (.mp4, .webm, .mkv) |
| `--fps <n>` | Frame rate (default: 60) |
| `--codec <codec>` | Video codec (e.g., libx264, libx265, libvpx-vp9) |
| `--bitrate <kbps>` | Video bitrate in kbps (0 = auto/CRF mode) |
| `--pix-fmt <fmt>` | Output pixel format (default: yuv420p) |
| `--video-scale <n>` | Output scale divisor (2 = half size for Retina) |

**Codec auto-detection:**

| Extension | Default Codec |
|-----------|---------------|
| `.mp4`, `.m4v`, `.mkv`, `.mov` | libx264 |
| `.webm` | libvpx-vp9 |

**Examples:**

```bash
# High quality H.264 video
mgfx run sketch.js --video /tmp/demo.mp4 --frames 600

# WebM for web compatibility
mgfx run sketch.js --video /tmp/demo.webm --fps 30 --frames 300

# Custom codec and bitrate
mgfx run sketch.js --video /tmp/demo.mp4 --codec libx265 --bitrate 5000 --frames 300

# Specific window size for video
mgfx run sketch.js --video /tmp/demo.mp4 --width 1920 --height 1080 --frames 600
```

**Notes:**
- Videos are recorded at the window's framebuffer resolution (respects HiDPI/Retina)
- ImGui is automatically disabled during recording for clean output
- Recording stops when `--frames` count is reached or app exits
- Uses CRF 18 for H.264/H.265 (visually lossless) and CRF 30 for VP9 when bitrate is not specified
- ffmpeg's own messages are hidden. The log shows the ffmpeg command, so run it by hand to see an error
- **Script time is real time, not video time**, so animations driven by the timestamp play at the wrong
  speed. See [Integration with Animation Time](#integration-with-animation-time) before recording one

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
mgfx run sketch.js \
    --video /tmp/smooth.mp4 --fps 120 --frames 600

# 240fps for extreme slow-motion (plays back at 4x slow-mo on 60fps display)
mgfx run sketch.js \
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
mgfx run sketch.js --video /tmp/hd.mp4 --width 1920 --height 1080 --frames 300

# For exact 1080p on Retina, use half the logical size
mgfx run sketch.js --video /tmp/1080p.mp4 --width 960 --height 540 --frames 300
```

### HiDPI/Retina Playback Size

On Retina displays, videos are recorded at **framebuffer resolution** (2× the window size), so an 800×600 window produces a 1600×1200 video. Video players display this at 1:1 pixel mapping, making the video appear **double the intended size**.

**Solution: Use `--video-scale 2`**

```bash
# Record with automatic Retina scaling
mgfx run sketch.js --video /tmp/demo.mp4 --video-scale 2 --frames 300
```

This captures the full 1600×1200 Retina framebuffer and downscales to 800×600 using high-quality Lanczos filtering during encoding. The result is a crisp video that plays at the correct size - sharper than recording at native 800×600 because it's supersampled from 2× resolution.

**How it works:**
- Input: 1600×1200 pixels from Retina framebuffer
- Lanczos downscale during ffmpeg encoding
- Output: 800×600 video with supersampled quality

**Alternative: Record at smaller window size**

```bash
# Use half the window size (300×300 window → 600×600 framebuffer → 600×600 video)
mgfx run sketch.js --video /tmp/out.mp4 --width 300 --height 300 --frames 300
```

Downside: Window is small during recording, no supersampling benefit.

**Recommendation:** Use `--video-scale 2` on Retina displays for the best combination of quality and correct playback size.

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
mgfx run sketch.js --video /tmp/output.mp4 --pix-fmt yuv444p --frames 300
```

**Comparison:**

| Pixel Format | Chroma | Edge Quality | File Size | Compatibility |
|--------------|--------|--------------|-----------|---------------|
| `yuv420p` (default) | 4:2:0 | Color fringing on edges | Smallest | Universal |
| `yuv444p` | 4:4:4 | Sharp, accurate colors | ~1.5× | Most players |

For natural video (camera footage), `yuv420p` is fine. For procedural graphics, `yuv444p` is recommended.

**Note:** H.264 with `yuv444p` is **not compatible with QuickTime Player**. Use ProRes for macOS compatibility (see below).

## HEVC 10-bit for macOS/QuickTime (Recommended)

For the best balance of quality and file size on macOS, use **HEVC 10-bit**. The 10-bit color depth eliminates gradient banding while maintaining small file sizes.

**Two steps:**

```bash
# Step 1: Record with HEVC 10-bit
mgfx run sketch.js --video /tmp/output.mov --codec libx265 --pix-fmt yuv420p10le --frames 300

# Step 2: Add hvc1 tag for QuickTime compatibility (instant, just remuxes)
ffmpeg -i /tmp/output.mov -c:v copy -tag:v hvc1 /tmp/output_qt.mov
```

**Why this works:**
- `libx265` with `yuv420p10le` = HEVC with 10-bit color (1024 vs 256 levels per channel)
- `-tag:v hvc1` = QuickTime-required HEVC tag (without it, QuickTime refuses to play)
- `-c:v copy` = no re-encoding, instant remux

**Controlling file size with --bitrate:**

The default CRF 18 produces high bitrates (~40 Mbps at 4K) for "visually lossless" quality. Use `--bitrate` to cap the bitrate for smaller files:

```bash
# 8 Mbps - good balance of quality and size for 4K
mgfx run sketch.js --video /tmp/output.mov --codec libx265 --pix-fmt yuv420p10le --bitrate 8000 --frames 300

# Then add hvc1 tag as above
ffmpeg -i /tmp/output.mov -c:v copy -tag:v hvc1 /tmp/output_qt.mov
```

**File size comparison (90 seconds at 4K):**

| Settings | Size | Bitrate | Quality |
|----------|------|---------|---------|
| CRF 18 (default) | 435 MB | ~40 Mbps | Visually lossless |
| **--bitrate 8000** | **120 MB** | ~10 Mbps | Excellent |
| --bitrate 4000 | ~60 MB | ~5 Mbps | Good |

**Recommended for 4K:** `--bitrate 8000` (8 Mbps) provides excellent quality at reasonable file sizes.

## ProRes for macOS/QuickTime

For maximum quality or when you need alpha channel support, use **ProRes**:

```bash
# ProRes 4:4:4 - best quality, QuickTime compatible
mgfx run sketch.js --video /tmp/output.mov --codec prores_ks --pix-fmt yuva444p10le --frames 300
```

**ProRes benefits:**
- Native QuickTime/macOS support
- 10-bit color depth (no banding in gradients)
- Full 4:4:4 chroma (sharp edges)
- Professional editing software compatible (Final Cut, DaVinci Resolve)

**ProRes tradeoff:**
- **Much larger files** (~50× larger than H.264)
- Example: 100 frames at 4K = ~6MB (H.264) vs ~300MB (ProRes)

**When to use ProRes:**
- Final delivery for macOS playback
- Source footage for video editing
- When gradient banding is unacceptable

**When to use H.264:**
- Web distribution
- File size matters
- Cross-platform compatibility

**ProRes profiles** (via `-profile:v` in ffmpeg, not exposed in CLI):

| Profile | Quality | Use Case |
|---------|---------|----------|
| proxy | Low | Offline editing |
| lt | Medium | Standard editing |
| standard | High | Broadcast |
| hq | Higher | High-quality broadcast |
| 4444 | Highest | With alpha channel |

## Integration with Animation Time

`mgfx run --video` renders as fast as it can, but `requestAnimationFrame` timestamps,
`performance.now()` and `Date.now()` still follow the real clock. If 60 frames take 0.5 s to render,
the script sees 0.5 s pass while the video lasts 1 s, so the motion looks half as fast as it should.

**Canvas 2D and shader sketches:** use `mgfx render`, whose clock advances exactly 1/fps per frame:

```bash
mgfx render sketch.js --duration 5 --fps 60 -o clip.mp4
```

**Sketches that need the GPU window** (post-processing, WebGPU, WebGL, p5): take the time from a frame
counter while recording, with the same rate as `--fps`:

```javascript
const FPS = 60;
let frame = 0;
function draw() {
    const time = frame++ / FPS;   // seconds of video, not of real time
    // ...
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

The same applies to C++ apps: compute the time from a frame count, not from a clock.

## Programmatic Video Recording

`Context::run()` records when `RunOptions` has a video path:

```cpp
mgfx::RunOptions options;
options.maxFrames = 300;
options.videoPath = "output.mp4";
options.videoFPS = 60;
options.videoCodec = "libx264";       // optional
options.videoBitrate = 8000;          // kbps, optional
options.videoPixelFormat = "yuv420p"; // optional
options.videoScale = 2;               // half size, for Retina displays

ctx->run(options);
```

## Troubleshooting

**"Failed to start ffmpeg"**
- Ensure ffmpeg is installed: `which ffmpeg`
- Check it's in PATH: `ffmpeg -version`

**Video plays too fast/slow**
- The animation probably uses real time: use `mgfx render` or a frame counter (see above)
- The `--fps` flag must match your intended playback rate. Duration = frames ÷ fps

**Choppy video**
- This shouldn't happen with offline rendering (every frame is captured)
- Real-time timestamps are uneven from frame to frame: take the time from a frame counter (see above)

**Large file sizes**
- Use `--bitrate` to limit bitrate: `--bitrate 2000` (2 Mbps)
- Try H.265: `--codec libx265` (50% smaller, same quality)

**Colors look wrong**
- Default pixel format `yuv420p` is most compatible
- For exact colors: `--pix-fmt yuv444p` (larger files, less compatible)
