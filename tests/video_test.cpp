#include <mgfx/mgfx_video.h>
#include "video_test_movie.h"
#include "include/core/SkImage.h"
#include "include/core/SkPixmap.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;

int main() {
    // A one-second movie, black then white, without an external encoder.
    const auto path = (std::filesystem::temp_directory_path() /
                       ("mgfx-video-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                        kTestMovieExtension)).string();
    struct Cleanup {
        const std::string& file;
        ~Cleanup() { std::remove(file.c_str()); }
    } cleanup{path};
    mgfx::VideoPlayer video;
    auto waitFor = [&](auto condition) {
        auto deadline = std::chrono::steady_clock::now() + 5s;
        do {
            video.update();
            if (condition()) return true;
            if (!video.error().empty()) break;
            runMainLoopBriefly();
            std::this_thread::sleep_for(1ms);
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    };
#define CHECK(expr) do { if (!(expr)) { std::cerr << #expr << " failed at " << video.position() \
    << "s: " << video.error() << '\n'; return 1; } } while (false)

    CHECK(!video.open("") && !video.error().empty());
    std::ofstream(path) << "invalid video";
    CHECK(video.open(path));
    CHECK(waitFor([&] { return !video.error().empty(); }));
    video.close();
    CHECK(writeTestMovie(path, 34, 24));
    CHECK(video.open(path, false));
    video.setVolume(0);
    CHECK(waitFor([&] { return video.frame() && video.duration() > 0.9; }));
    CHECK(video.isPaused());
    auto first = sk_ref_sp(video.frame());
    CHECK(first->width() == 34 && first->height() == 24);
    SkPixmap pixels;
    CHECK(video.seek(0.7));
    CHECK(waitFor([&] {
        return video.frame()->peekPixels(&pixels) && SkColorGetR(pixels.getColor(0, 0)) > 230;
    }));
    CHECK(video.isPaused());
    video.play();
    CHECK(waitFor([&] { return video.ended(); }));
    CHECK(video.seek(0));
    CHECK(!video.ended() && video.isPaused());
    video.play();
    CHECK(waitFor([&] { return video.ended(); }));
    video.setLooping(true);
    video.play();
    CHECK(waitFor([&] { return video.position() < 0.4 && !video.ended(); }));
    CHECK(waitFor([&] { return video.position() > 0.6; }));
    CHECK(waitFor([&] { return video.position() < 0.4 && !video.ended(); }));
    video.pause();
    CHECK(video.isPaused());
    video.close();
    CHECK(!video.frame() && !video.update() && video.error().empty());
    CHECK(first->peekPixels(&pixels) && SkColorGetR(pixels.getColor(0, 0)) < 20);

    // Portrait phone video: landscape frames that the player must turn upright.
#ifdef MGFX_TEST_VIDEO_ROTATION
    CHECK(writeTestMovie(path, 34, 24, true));
    CHECK(video.open(path, false));
    CHECK(waitFor([&] { return video.frame() != nullptr; }));
    CHECK(video.frame()->width() == 24 && video.frame()->height() == 34);
    CHECK(video.frame()->peekPixels(&pixels));
    CHECK(SkColorGetR(pixels.getColor(12, 4)) < 20 && SkColorGetR(pixels.getColor(12, 29)) > 230);
    video.close();
#endif
}
