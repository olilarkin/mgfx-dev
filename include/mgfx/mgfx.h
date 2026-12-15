#pragma once

// MGFX - Multi-window Graphics Framework
//
// Convenience header that includes core MGFX headers.
// Additional headers available separately:
//   - mgfx_dialogs.h - Native dialogs (file picker, message box, color picker)
//   - mgfx_popup_menu.h - Native popup/context menus
//
// Graphite-dependent features (MGFX_HAS_GRAPHITE) are included automatically
// when building with Skia Graphite backend.

#include "mgfx_types.h"
#include "mgfx_events.h"
#include "mgfx_window.h"
#include "mgfx_context.h"
#include "mgfx_gamepad.h"
#include "mgfx_beat_clock.h"

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_graphite.h"
#include "mgfx_canvas.h"
#include "mgfx_resources.h"
#include "mgfx_shader.h"
#include "mgfx_fonts.h"
#include "mgfx_textinput.h"
#include "mgfx_offscreen3d.h"
#ifdef __APPLE__
#include "mgfx_iosurface_texture.h"
#endif
#include "mgfx_framecapture.h"
#include "mgfx_waveform.h"
#ifdef MGFX_HAS_SVG
#include "mgfx_svg.h"
#endif
#endif
