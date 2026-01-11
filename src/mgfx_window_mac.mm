#include "mgfx_window.h"
#import <ApplicationServices/ApplicationServices.h>

namespace mgfx {

void platformHideCursor() {
    CGDisplayHideCursor(kCGDirectMainDisplay);
}

void platformShowCursor() {
    CGDisplayShowCursor(kCGDirectMainDisplay);
}

} // namespace mgfx
