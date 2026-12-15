#include <mgfx/mgfx_video.h>
#include "include/core/SkImage.h"
#include "include/core/SkPixmap.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;

int main() {
    // A one-second YUV4MPEG2 movie, black then white, without an external encoder.
    const auto path = "mgfx-video-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".y4m";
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
            std::this_thread::sleep_for(5ms);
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
    {
        std::ofstream movie(path, std::ios::binary);
        movie << "YUV4MPEG2 W34 H24 F10:1 Ip A1:1 C420jpeg\n";
        for (int i = 0; i < 10; ++i)
            movie << "FRAME\n" << std::string(34 * 24, i < 5 ? 16 : char(235))
                  << std::string(34 * 12, char(128));
        CHECK(movie.good());
    }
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
}
