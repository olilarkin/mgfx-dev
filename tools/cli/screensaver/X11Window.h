#pragma once

// Kept apart from Xlib.h, whose macros clash with Skia and MGFX headers.
namespace mgfx_saver::x11 {
bool open();  // Connects to $DISPLAY. False if libX11 or the display is missing.
void close();
unsigned long rootWindow();
bool size(unsigned long window, int& width, int& height);  // False once the window is gone
}  // namespace mgfx_saver::x11
