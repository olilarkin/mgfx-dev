#include "mgfx_beat_clock.h"

#include <atomic>
#include <cmath>

#ifdef MGFX_HAS_LINK
#include <ableton/Link.hpp>
#endif

namespace mgfx {

namespace {
bool validTempo(double bpm) { return bpm >= 20 && bpm <= 999; }

// Link represents beats in millionths. Keep invalid or sub-resolution
// quantums out of its integer phase calculation.
double checkedQuantum(double q) { return q >= 0.000001 && q <= 1000000 ? q : 4; }
}

#ifdef MGFX_HAS_LINK
struct BeatClock::Impl {
    explicit Impl(double bpm) : link(bpm) {}
    ableton::Link link;
    Time lastTransportCommit = link.clock().micros();

    static BeatSnapshot read(const ableton::Link::SessionState& state, Time at, double q) {
        return {at, state.tempo(), state.beatAtTime(at, q), state.phaseAtTime(at, q),
                q, state.isPlaying(), state.timeForIsPlaying()};
    }
};

BeatClock::Time BeatClock::now() const noexcept { return impl_->link.clock().micros(); }

BeatSnapshot BeatClock::capture(Time at, double q) const {
    return Impl::read(impl_->link.captureAppSessionState(), at, checkedQuantum(q));
}

BeatSnapshot BeatClock::captureAudio(Time at, double q) noexcept {
    return Impl::read(impl_->link.captureAudioSessionState(), at, checkedQuantum(q));
}

bool BeatClock::setTempo(double bpm) {
    if (!validTempo(bpm)) return false;
    auto state = impl_->link.captureAppSessionState();
    state.setTempo(bpm, now());
    impl_->link.commitAppSessionState(state);
    return true;
}

void BeatClock::setPlaying(bool playing) {
    auto state = impl_->link.captureAppSessionState();
    if (state.isPlaying() == playing) return;
    // Link ignores transport commits with equal microsecond timestamps.
    // Only the control thread writes transport state.
    auto at = now();
    while (at == impl_->lastTransportCommit) at = now();
    state.setIsPlaying(playing, at);
    impl_->link.commitAppSessionState(state);
    impl_->lastTransportCommit = now();
}

bool BeatClock::setLinkEnabled(bool enabled) {
    impl_->link.enable(enabled);
    return linkEnabled() == enabled;
}
bool BeatClock::linkEnabled() const { return impl_->link.isEnabled(); }
size_t BeatClock::numPeers() const { return impl_->link.numPeers(); }
bool BeatClock::setStartStopSync(bool enabled) {
    impl_->link.enableStartStopSync(enabled);
    return startStopSync() == enabled;
}
bool BeatClock::startStopSync() const { return impl_->link.isStartStopSyncEnabled(); }

#else
struct BeatClock::Impl {
    struct Timeline {
        Time origin;
        double bpm;
        double beat = 0;
        bool playing = false;
        Time transportTime{};

        BeatSnapshot read(Time at, double q) const {
            const double b = beat + (at - origin).count() * bpm / 60000000.0;
            return {at, bpm, b, b - std::floor(b / q) * q, q, playing, transportTime};
        }
    };

    static Time currentTime() {
        return std::chrono::duration_cast<Time>(std::chrono::steady_clock::now().time_since_epoch());
    }
    explicit Impl(double bpm) : app{currentTime(), bpm}, slots{app, app, app} {}

    // Single writer and single audio reader each own one slot. Exchange the
    // middle slot to publish the latest edit without locking or spinning.
    Timeline app;
    Timeline slots[3];
    static constexpr unsigned dirty = 4;
    std::atomic<unsigned> middle{1};
    unsigned writer = 0;
    unsigned reader = 2;

    void publish() {
        slots[writer] = app;
        writer = middle.exchange(writer | dirty, std::memory_order_acq_rel) & ~dirty;
    }
    const Timeline& audio() {
        if (middle.load(std::memory_order_acquire) & dirty)
            reader = middle.exchange(reader, std::memory_order_acq_rel) & ~dirty;
        return slots[reader];
    }
};

BeatClock::Time BeatClock::now() const noexcept { return Impl::currentTime(); }
BeatSnapshot BeatClock::capture(Time at, double q) const {
    return impl_->app.read(at, checkedQuantum(q));
}
BeatSnapshot BeatClock::captureAudio(Time at, double q) noexcept {
    return impl_->audio().read(at, checkedQuantum(q));
}
bool BeatClock::setTempo(double bpm) {
    if (!validTempo(bpm)) return false;
    const auto at = now();
    auto& app = impl_->app;
    app.beat = app.read(at, 4).beat;
    app.origin = at;
    app.bpm = bpm;
    impl_->publish();
    return true;
}
void BeatClock::setPlaying(bool playing) {
    if (impl_->app.playing == playing) return;
    impl_->app.playing = playing;
    impl_->app.transportTime = now();
    impl_->publish();
}
bool BeatClock::setLinkEnabled(bool enabled) { return !enabled; }
bool BeatClock::linkEnabled() const { return false; }
size_t BeatClock::numPeers() const { return 0; }
bool BeatClock::setStartStopSync(bool enabled) { return !enabled; }
bool BeatClock::startStopSync() const { return false; }
#endif

BeatClock::BeatClock(double bpm) : impl_(std::make_unique<Impl>(validTempo(bpm) ? bpm : 120)) {}
BeatClock::~BeatClock() = default;

} // namespace mgfx
