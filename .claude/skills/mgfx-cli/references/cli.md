# mgfx commands

Contents: [run](#run) · [render](#render) · [Replaying input](#replaying-input) ·
[test](#test) · [Presets](#presets) · [compile](#compile) · [Screen savers](#screen-savers) ·
[TypeScript](#typescript) · [Diagnostics](#diagnostics) · [serve](#serve)

`mgfx --help` and `mgfx run --help` describe the installed version and win over this file.

## run

```sh
mgfx run sketch.js --watch --title "My sketch" --width 1280 --height 720
mgfx run sketch.js --headless --frames 10 --screenshot out.png --diagnostics=json
```

| Option | Effect |
|---|---|
| `--live` | Watch source and imports, preserving parameter values and `mgfx.state()` data |
| `-w`, `--watch` | Start fresh when the entry file changes |
| `--fullscreen` | Start full screen |
| `--headless` | Hidden window. Still needs a GPU and display session |
| `--frames N` | Exit after N frames |
| `--screenshot out.png` | Save a frame (`.png` or `.jpg`, `--quality` for JPEG) |
| `--screenshot-frame N` | Which frame to save |
| `--region x,y,w,h` | Crop the screenshot, in image pixels |
| `--no-hidpi` | Capture at the requested size. Otherwise screenshots and video are twice as large on a Retina display |
| `--video out.mp4` | Record the window (needs ffmpeg). The way to export GPU-only effects |
| `--benchmark` | Print the frame rate. Use with `--no-vsync` to see the headroom |
| `--backend raster` | Canvas 2D without display or GPU |
| `--p5`, `--p5-sound` | Run a p5.js 1.x sketch |
| `-q` | Hide stdout |

With `--video`, script time advances by 1/fps per frame, so motion plays at the right speed. Audio keeps
running in real time, and the video has no audio track.

A GPU run or a compiled app may leave an `imgui.ini` (panel layout) in the current folder.
It is safe to delete.

## render

Deterministic, display-free output. The same seed, size and time give the same pixels,
because `Math.random()`, `Date.now()`, timers and frame timestamps are all virtual.

```sh
mgfx render sketch.js --time 2.5 --seed 42 --width 960 --height 640 -o frame.png
mgfx render sketch.js --duration 10 --fps 60 -o clip.mp4
mgfx render sketch.js --duration 3 --fps 25 -o clip.gif
mgfx render sketch.js --frames 120 -o 'img-{frame}.png'
```

- `-o` is required. MP4 and GIF need ffmpeg on PATH.
- Quote `{frame}`. It becomes six digits from `000001`, so ffmpeg reads `img-%06d.png`.
- A PNG is transparent wherever the sketch paints nothing. MP4 and direct GIF turn that black.
- Stills take `--time` (seconds) or `--frames`; animations take `--duration` or `--frames`.
- The defaults are 800 × 600, 60 fps, one frame and seed 0.
- `--backend`, `--region` and `--screenshot` belong to `run` and are rejected here.
- There is no audio track. For a seamless loop, make all motion periodic over the duration.

Direct GIF export dithers flat colors, which looks speckled and makes large files. For
logos, charts and anything transparent, render PNGs and build the GIF with its own palette:

```sh
mgfx render sketch.js --duration 4 --fps 25 -o 'img-{frame}.png'
ffmpeg -framerate 25 -i img-%06d.png -vf "split[a][b];[a]palettegen=reserve_transparent=1[p];[b][p]paletteuse=dither=none:alpha_threshold=128" -loop 0 clip.gif
```

Keep the default dithering (drop `dither=none`) for gradients and glows, which would band.

## Replaying input

`--events file` works with `render`, `test` and `run --backend raster`. Each line is a frame
number (from 1, in order) and an event:

```text
# drag, then keys
1 mousemove 30 40
2 mousedown 30 40 0
3 mousemove 80 40
4 mouseup 80 40 0
5 wheel 80 40 0 -1
6 keydown ArrowRight
9 keyup ArrowRight
```

```sh
mgfx render game.js --frames 60 --events input.txt -o after.png
```

Buttons are 0 left, 1 middle, 2 right, and a release also sends `click`. Keys are single
characters or `Space`, `Enter`, `Escape`, `Tab`, `Backspace` and the four `Arrow…` keys.
Give `--frames` a value at least as large as the last event's frame. `console.log` from the
sketch goes to stdout, which is a quick way to check game state.

## test

```sh
mgfx render sketch.js --time 1 -o expected.png      # look at it, then keep it
mgfx test sketch.js --time 1 --reference expected.png --diff diff.png --json
```

Exits 1 if the picture changed. Use the same size, seed, time and events as the reference.
`--tolerance N` (0–255 per channel) and `--max-different-pixels N` loosen the comparison,
which helps with text across machines with different fonts.

## Presets

Parameters declared with `mgfx.param()` can be set from a JSON file:

```sh
echo '{"speed": 2}' > fast.json
mgfx run sketch.js --params fast.json
mgfx run sketch.js --save-params mine.json    # writes the final slider values on exit
```

Unknown names and out-of-range values fail. `render` and `test` accept `--params` too.

## compile

```sh
mgfx compile sketch.js --include assets -o MySketch            # standalone app
mgfx compile sketch.js --include assets --bundle-only -o my.bundle   # small, run with mgfx
mgfx compile sketch.js --include assets -o sketch.html        # one web page, about 6 MB
mgfx compile sketch.js --include assets --web -o site         # folder for a web server
```

- Static `import`s are packaged automatically. **Images, sounds, JSON and dynamically
  imported files are not**. Leaving one out is no error, and `compile` only warns about paths
  written out in quotes, so list each file or
  folder with `--include` and then test the result from another folder:
  `./MySketch --headless --frames 5 --screenshot check.png --diagnostics=json`.
- Paths are relative to the current folder, and everything must be inside `--root` (default:
  the current folder). Existing output is replaced.
- The app is for the platform that built it, and is about the size of `mgfx` itself. On
  Windows, `--upx` shrinks it if UPX is installed.
- The window title comes from the script: `window.title = "My Sketch"`.
- The source is packaged, not encrypted.

**Giving it to someone else.** Tell the user what the other person needs:

- The same system and CPU type. On macOS it also needs at least the macOS version `mgfx`
  itself was built for, which can be very recent. Check with `file MySketch` and
  `otool -l MySketch | grep -A4 LC_BUILD_VERSION` (`minos`).
- Send a zip (`zip MySketch.zip MySketch`), which keeps the file executable.
- It has no valid code signature, so a Mac that downloaded it blocks it until
  `xattr -d com.apple.quarantine MySketch` is run in Terminal.
- It is a bare program, not a `.app` bundle.
- If they have `mgfx` too, a `.bundle` avoids all of this: `mgfx run my.bundle`.

## Screen savers

```sh
mgfx compile sketch.js --screensaver -o Ribbons
```

This writes `Ribbons.saver` on macOS (copy to `~/Library/Screen Savers/`), `Ribbons.scr` on
Windows (right-click, Install) and a program for XScreenSaver or an idle daemon on Linux.
It can't be combined with `--bundle-only`. Sliders and ImGui are off in a screen saver, so
choose good defaults.

## TypeScript

`run`, `render`, `test` and `compile` accept a `.ts` entry if `esbuild` is on PATH or
`MGFX_ESBUILD` names it. This strips types without checking them. To check, run
`npx --yes --package typescript@5.9.3 tsc --noEmit -p .` in a folder made by `mgfx init --ts`.
For JavaScript the same command works with `-p jsconfig.json`, and is a fast way to find
calls to APIs that mgfx does not have.

## Diagnostics

`--diagnostics=json` on `run` and `compile` writes one object per problem to stderr, with
`severity`, `code`, `message` and, when known, `file`, `line` and `column`. It also makes an
uncaught script error fail the run. `console.warn` and `console.error` are reported without
failing it.

## serve

`mgfx serve --stdio` keeps one raster session open and takes JSON-RPC lines: `load`, `set`,
`input`, `step`, `capture`, `inspect`, `errors`, `reload`, `shutdown`. It suits tools that
step through a sketch interactively. For a few checks, separate `render` calls are simpler.

```json
{"jsonrpc":"2.0","id":1,"method":"load","params":{"path":"sketch.js","seed":42}}
{"jsonrpc":"2.0","id":2,"method":"input","params":{"event":"mousedown 100 80 0"}}
{"jsonrpc":"2.0","id":3,"method":"step","params":{"frames":2}}
{"jsonrpc":"2.0","id":4,"method":"capture","params":{"path":"frame.png"}}
{"jsonrpc":"2.0","id":5,"method":"shutdown"}
```

Set `mgfx.inspect = () => ({ score, lives })` in the sketch to expose state. `inspect`
returns it as `result.sketch.state`.
