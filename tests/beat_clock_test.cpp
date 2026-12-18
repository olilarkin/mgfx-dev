#include <mgfx/mgfx_beat_clock.h>
#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#endif
#include <cmath>
#include <cstdio>
#include <limits>
#include <string_view>
#include <thread>

using namespace std::chrono_literals;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

// Manual test only. Join without changing the tempo or transport of any existing session.
static int peerTest() {
    mgfx::BeatClock a(123), b(123);
    CHECK(a.setLinkEnabled(true) && b.setLinkEnabled(true));
    for (int i = 0; i < 100; ++i) {
        std::this_thread::sleep_for(100ms);
        if (!a.numPeers() || !b.numPeers()) continue;
        const auto t = a.now();
        const auto x = a.capture(t), y = b.capture(t);
        const double delta = std::abs(std::remainder(x.phase - y.phase, 4.0));
        if (delta < 0.02 && std::abs(x.bpm - y.bpm) < 0.01) {
            std::printf("Peers %zu / %zu, phase difference %.6f beats\n", a.numPeers(), b.numPeers(), delta);
            CHECK(a.setLinkEnabled(false) && b.setLinkEnabled(false));
            return 0;
        }
    }
    std::fprintf(stderr, "No synchronized peers within 10 seconds\n");
    return 1;
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--peers") return peerTest();
    mgfx::BeatClock clock;
    CHECK(!clock.linkEnabled() && !clock.numPeers() && !clock.startStopSync());
    CHECK(!clock.setTempo(0) && !clock.setTempo(1000));
    CHECK(!clock.setTempo(std::numeric_limits<double>::quiet_NaN()));
    const auto t = clock.now();
    const auto visual = clock.capture(t, 3);
    const auto audio = clock.captureAudio(t, 3);
    CHECK(!visual.playing && visual.bpm == 120);
    CHECK(std::abs(visual.beat - audio.beat) < 0.00001);
    CHECK(std::abs(clock.capture(t + 500ms).beat - audio.beatAtFrame(24000, 48000)) < 0.00001);
    const auto past = clock.capture(t - 1s, 3);
    CHECK(past.phase >= 0 && past.phase < 3);
    CHECK(clock.capture(t, 0).quantum == 4);
    CHECK(clock.setTempo(90));
    const auto changed = clock.capture(clock.now());
    CHECK(std::abs(changed.bpm - 90) < 0.001);
    CHECK(std::abs(changed.beat - visual.beat) < (changed.time - t).count() * 0.000002 + 0.001);
    clock.setPlaying(true);
    CHECK(clock.capture(clock.now()).playing);
    clock.setPlaying(false);
    CHECK(!clock.capture(clock.now()).playing);
#ifdef MGFX_HAS_LINK
    // Consecutive commits can land in the same Link clock tick.
    for (int i = 0; i < 100; ++i) {
        const bool playing = i % 2 == 0;
        clock.setPlaying(playing);
        CHECK(clock.capture(clock.now()).playing == playing);
    }
    CHECK(clock.setStartStopSync(true) && clock.startStopSync());
    CHECK(clock.setStartStopSync(false));
#else
    CHECK(!clock.setLinkEnabled(true) && !clock.setStartStopSync(true));
#endif
    std::thread writer([&] {
        for (int i = 0; i < 1000; ++i) clock.setTempo(i % 2 ? 80 : 160);
        clock.setTempo(96);
    });
    bool valid = true;
    for (int i = 0; i < 2000; ++i) {
        const auto s = clock.captureAudio(clock.now());
        valid &= std::isfinite(s.beat) && s.phase >= 0 && s.phase < 4 && s.bpm >= 20;
    }
    writer.join();
    CHECK(valid);
#ifdef MGFX_HAS_LINK
    // The writer can finish while Link's worker is still processing commits.
    for (int i = 0; i < 100; ++i) {
        std::this_thread::sleep_for(1ms);
        if (std::abs(clock.captureAudio(clock.now()).bpm - 96) < 0.001) break;
    }
#endif
    CHECK(std::abs(clock.captureAudio(clock.now()).bpm - 96) < 0.001);
#ifdef MGFX_HAS_JS
    // The host and script must use the same timeline, including after reload.
    auto shared = std::make_shared<mgfx::BeatClock>(100);
    mgfx::JsContext js(nullptr);
    js.setBeatClock(shared);
    CHECK(js.executeScript("if (mgfx.clock.capture().bpm !== 100) throw Error('host tempo');"
                           "mgfx.clock.setTempo(125); mgfx.clock.setPlaying(true);"));
    const auto block = shared->captureAudio(shared->now() + 10ms);
    CHECK(block.playing && std::abs(block.bpm - 125) < 0.001);
    js.reload();
    CHECK(js.beatClock() == shared);
    CHECK(js.executeScript("if (!mgfx.clock.capture().playing) throw Error('transport lost');"));
#endif
    return 0;
}
