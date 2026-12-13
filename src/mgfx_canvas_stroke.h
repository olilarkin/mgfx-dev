#pragma once

#include "mgfx_canvas.h"
#include "include/core/SkPaint.h"

namespace mgfx::detail {

inline SkPaint::Cap lineCapToSkia(LineCap cap) {
    switch (cap) {
        case LineCap::Butt: return SkPaint::kButt_Cap;
        case LineCap::Round: return SkPaint::kRound_Cap;
        case LineCap::Square: return SkPaint::kSquare_Cap;
    }
    return SkPaint::kButt_Cap;
}

inline SkPaint::Join lineJoinToSkia(LineJoin join) {
    switch (join) {
        case LineJoin::Miter: return SkPaint::kMiter_Join;
        case LineJoin::Round: return SkPaint::kRound_Join;
        case LineJoin::Bevel: return SkPaint::kBevel_Join;
    }
    return SkPaint::kMiter_Join;
}


} // namespace mgfx::detail
