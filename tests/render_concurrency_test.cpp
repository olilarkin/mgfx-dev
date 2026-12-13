#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_waveform.h>
#ifdef MGFX_TEST_PLAYER
#include <mgfx/mgfx_audio_decode.h>
#include <mgfx/mgfx_player.h>
#include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <stdexcept>
#include <thread>

namespace {

using namespace std::chrono_literals;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

void wait(std::promise<void>& signal, const char* message) {
    check(signal.get_future().wait_for(5s) == std::future_status::ready, message);
}

void testScheduler(mgfx::Context& ctx) {
    // With no windows the only possible wakeup is the update queue itself.
    ctx.start();
    check(ctx.isRunning(), "start publishes running state");
    std::promise<void> nested;
    ctx.postUpdate([&] {
        ctx.postUpdate([&] { nested.set_value(); });
    });
    wait(nested, "nested post wakes idle worker");

    std::promise<void> drained;
    int count = 0;
    auto post = [&] {
        for (int i = 0; i < 250; ++i) ctx.postUpdate([&] { ++count; });
    };
    std::thread a(post), b(post);
    a.join();
    b.join();
    ctx.postUpdate([&] { drained.set_value(); });
    wait(drained, "concurrent producers drained");
    check(count == 500, "each update ran once");
    ctx.quit();
    auto limit = std::chrono::steady_clock::now() + 5s;
    while (ctx.isRunning() && std::chrono::steady_clock::now() < limit) {
        std::this_thread::sleep_for(1ms);
    }
    check(!ctx.isRunning(), "quit wakes idle worker");

    std::promise<void> stopped;
    ctx.start();
    ctx.postUpdate([&] {
        ctx.stop();
        stopped.set_value();
    });
    wait(stopped, "worker can request its own stop");
    ctx.stop();
    for (int i = 0; i < 30; ++i) {
        ctx.start();
        ctx.start();
        ctx.stop();
        ctx.stop();
    }

    mgfx::Config config;
    config.width = config.height = 96;
    config.hidden = true;
    auto* window = ctx.createWindow(config);
    check(window != nullptr, "create hidden window");
    std::promise<void> entered, resume, second, third;
    int frames = 0;
    window->setRenderCallback([&](auto) {
        ++frames;
        if (frames == 1) {
            entered.set_value();
            resume.get_future().wait();
        } else if (frames == 2) {
            second.set_value();
            window->invalidate();
        } else if (frames == 3) {
            third.set_value();
        }
    });
    ctx.start();
    wait(entered, "initial render");
    window->invalidate();
    resume.set_value();
    wait(second, "external invalidation during render survives");
    wait(third, "render callback invalidation survives");
    ctx.stop();
    check(!window->isDirty() && frames == 3, "dirty flags consumed once");
    window->close();
    ctx.flushPendingWindowDestruction();
}

struct Decoder final : mgfx::WaveformDecoder {
    explicit Decoder(uint64_t samples = 65536) : samples(samples) {}
    ~Decoder() override {
        if (released) released->set_value();
    }
    uint32_t sampleRate() const override { return 48000; }
    uint64_t revision = 1;
    uint64_t cacheRevision() const override { return revision; }
    uint64_t totalSamples() const override { return samples; }
    uint32_t channelCount() const override { return 1; }
    uint64_t decode(uint64_t, uint64_t count, float* buffer, uint32_t) override {
        if (fail) throw std::runtime_error("decoder failure");
        if (started) {
            started->set_value();
            started = nullptr;
            std::this_thread::sleep_for(20ms);
        }
        std::fill_n(buffer, count, revision == 1 ? 0.25f : 0.5f);
        return count;
    }
    uint64_t samples;
    std::promise<void>* started = nullptr;
    std::promise<void>* released = nullptr;
    bool fail = false;
};

#ifdef MGFX_TEST_PLAYER
void testAudioReload() {
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    check(SDL_InitSubSystem(SDL_INIT_AUDIO), "initialize dummy audio");
    {
        std::atomic<bool> entered{false}, release{false}, exited{false};
        mgfx::AudioPlayer player;
        mgfx::AudioData audio;
        audio.channels = 6;
        audio.sampleRate = 44100;
        audio.samples.resize(44100);
        check(!player.loadFromAudioData(audio) && !player.isLoaded(), "reject surround audio");
        audio.channels = 2;
        audio.samples.pop_back();
        check(!player.loadFromAudioData(audio), "reject partial stereo frame");
        audio.samples.push_back(0);
        check(player.loadFromAudioData(audio), "accept stereo");
        audio.channels = 1;
        check(player.loadFromAudioData(audio), "load silent audio");
        player.setSampleCallback([&](const float*, size_t, int) {
            entered = true;
            while (!release.load()) std::this_thread::yield();
            exited = true;
        });
        player.play();
        auto limit = std::chrono::steady_clock::now() + 5s;
        while (!entered && std::chrono::steady_clock::now() < limit) {
            std::this_thread::sleep_for(1ms);
        }
        check(entered, "dummy audio callback started");
        std::thread resume([&] {
            std::this_thread::sleep_for(20ms);
            release = true;
        });
        check(player.loadFromAudioData(audio), "replace playing buffer");
        bool synchronized = exited.load();
        resume.join();
        check(synchronized && !player.isPlaying(), "reload waits for in-flight audio");
        const auto owner = std::this_thread::get_id();
        bool retired = false;
        auto token = std::shared_ptr<int>(new int, [&](int* p) {
            retired = std::this_thread::get_id() == owner;
            delete p;
        });
        entered = false;
        release = false;
        player.setSampleCallback([&, token](const float*, size_t, int) {
            entered = true;
            while (!release.load()) std::this_thread::yield();
        });
        token.reset();
        player.play();
        limit = std::chrono::steady_clock::now() + 5s;
        while (!entered && std::chrono::steady_clock::now() < limit)
            std::this_thread::sleep_for(1ms);
        check(entered, "visualization callback started");
        std::thread finish([&] {
            std::this_thread::sleep_for(20ms);
            release = true;
        });
        player.setSampleCallback({});
        finish.join();
        player.stop();
        check(retired, "control thread retires visualization callback");
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
#endif

void testWaveforms(mgfx::Context& ctx, const std::filesystem::path& dir) {
    const auto path = (dir / "wave.cache").string();
    const auto owner = std::this_thread::get_id();
    mgfx::WaveformEditor editor(ctx);
    std::promise<void> finished;
    auto decoder = std::make_unique<Decoder>();
    decoder->released = &finished;
    int calls = 0;
    float last = 0;
    editor.load(std::move(decoder), path, [&](float p) {
        check(std::this_thread::get_id() == owner, "progress on frame thread");
        check(p > last && p <= 1, "progress increases");
        last = p;
        ++calls;
    });
    mgfx::WaveformEditor moved(std::move(editor));
    wait(finished, "decoder finished");
    check(!calls && moved.isBuilding() && !moved.isLoaded(), "publication waits for frame");
    ctx.runFrame();
    check(moved.isLoaded() && !moved.isBuilding() && moved.totalSamples() == 65536,
          "result follows moved editor");
    check(last == 1 && calls <= 100 && moved.buildProgress() == 1, "bounded progress");

    auto stale = [](float) { check(false, "stale progress callback"); };
    std::promise<void> queued;
    decoder = std::make_unique<Decoder>(2048);
    decoder->released = &queued;
    moved.load(std::move(decoder), (dir / "old.cache").string(), stale);
    wait(queued, "old result already queued");
    moved.load(std::make_unique<Decoder>(), path);
    check(moved.isLoaded(), "synchronous cache hit");
    ctx.runFrame();
    check(moved.totalSamples() == 65536, "queued result cannot replace cache hit");

    std::promise<void> rebuilt;
    decoder = std::make_unique<Decoder>();
    decoder->revision = 2;
    decoder->released = &rebuilt;
    moved.load(std::move(decoder), path);
    check(moved.isBuilding(), "changed samples with identical dimensions invalidate cache");
    wait(rebuilt, "rebuild changed source");
    ctx.runFrame();
    check(moved.isLoaded(), "publish changed source");

    std::promise<void> started, released;
    decoder = std::make_unique<Decoder>();
    decoder->started = &started;
    decoder->released = &released;
    moved.load(std::move(decoder), (dir / "cancel.cache").string(), stale);
    wait(started, "decode in flight");
    moved.unload();
    check(released.get_future().wait_for(0s) == std::future_status::ready, "unload joined worker");
    ctx.runFrame();
    check(!moved.isBuilding() && !moved.isLoaded() && moved.buildProgress() == 0, "unloaded");

    std::promise<void> failed;
    decoder = std::make_unique<Decoder>();
    decoder->fail = true;
    decoder->released = &failed;
    moved.load(std::move(decoder), (dir / "error.cache").string(), stale);
    wait(failed, "decoder failure handled");
    ctx.runFrame();
    check(!moved.isBuilding() && !moved.isLoaded(), "failure clears pending state");

    {
        mgfx::WaveformEditor temporary(ctx);
        std::promise<void> done;
        decoder = std::make_unique<Decoder>();
        decoder->released = &done;
        temporary.load(std::move(decoder), (dir / "destroy.cache").string(), stale);
        wait(done, "result queued before destruction");
    }
    ctx.runFrame();

    // Integration: a clean, windowless threaded context must publish the result.
    std::promise<void> published;
    moved.load(std::make_unique<Decoder>(512), (dir / "thread.cache").string(), [&](float p) {
        check(std::this_thread::get_id() != owner, "threaded progress on render worker");
        if (p == 1) {
            check(moved.isLoaded() && !moved.isBuilding(), "completion observes ready data");
            moved.unload();
            published.set_value();
        }
    });
    ctx.start();
    wait(published, "threaded completion can unload");
    ctx.stop();
    check(!moved.isLoaded(), "completion unload persisted");
}

} // namespace

int main() {
    mgfx::ContextOptions options;
    options.pluginMode = true;
    auto ctx = mgfx::Context::Create(options);
    check(ctx != nullptr, "create context");
    testScheduler(*ctx);
#ifdef MGFX_TEST_PLAYER
    testAudioReload();
#endif
    auto dir = std::filesystem::path("waveform-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(dir), "create test cache directory");
    testWaveforms(*ctx, dir);
    std::filesystem::remove_all(dir);
    return 0;
}
