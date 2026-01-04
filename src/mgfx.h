#pragma once

// MGFX - Multi-window Graphics Framework
// Convenience header that includes all public MGFX headers

#include "mgfx_types.h"
#include "mgfx_events.h"
#include "mgfx_window.h"
#include "mgfx_context.h"

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_graphite.h"
#include "mgfx_canvas.h"
#include "mgfx_resources.h"
#include "mgfx_shader.h"
#include "mgfx_fonts.h"
#include "mgfx_textinput.h"
#include "mgfx_offscreen3d.h"
#ifdef MGFX_HAS_SVG
#include "mgfx_svg.h"
#endif
#endif
