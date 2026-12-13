# MGFX source layout

Public headers live in [include/mgfx](../include/mgfx). Applications can use
`#include <mgfx/mgfx.h>` from a checkout or an installation. CMake lists the
installed headers in `MGFX_PUBLIC_HEADERS`. Put
implementation files and feature-specific private headers together, including
platform variants such as `dialogs/mgfx_dialogs_mac.mm`.

| Directory | Contents |
| --- | --- |
| `audio/` | Audio decoding, playback and sound effects |
| `canvas/` | Canvas2D, Path2D and SVG |
| `core/` | Context, windows, gamepads and tracing |
| `dialogs/` | Native dialogs and popup menus |
| `graphics/` | Skia, Graphite, shaders, offscreen rendering and post-processing |
| `js/` | JavaScript runtime and bindings |
| `media/` | Camera and frame capture |
| `nodes/` | Node graph, registry and editor canvas |
| `resources/` | Resource loading and platform bundles |
| `text/` | Fonts, paragraphs, Markdown and text input |
| `texteditor/` | Text editing, shaping and word boundaries |
| `waveform/` | Waveform editor, cache, renderer and shaders |
| `webview/` | Web views and native subviews |
| `widgets/` | Widget hierarchy, controls and interaction |

Register new source files in the relevant feature block in the root
`CMakeLists.txt` so optional builds only compile the code they need.
