#pragma once

#include <string>

// File extension the backend under test can play, including the dot.
extern const char* const kTestMovieExtension;

// Writes a one-second, 10 fps movie without an external encoder. Normally
// frames 0-4 are black and 5-9 white. With rotate90, every frame is dark on
// the left and bright on the right, and the track asks players to turn it
// 90 degrees clockwise, as phones store portrait video. Returns false on
// failure or if the backend's format cannot express the request.
bool writeTestMovie(const std::string& path, int width, int height, bool rotate90 = false);

// Lets the platform deliver player updates while the test waits on the main
// thread. AVFoundation updates its players on the main run loop, which an
// application's event loop runs and this test runs here.
void runMainLoopBriefly();
