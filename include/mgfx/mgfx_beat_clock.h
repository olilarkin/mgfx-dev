#pragma once

#include "mgfx_types.h"
#include <chrono>
#include <memory>

namespace mgfx {

/// The timeline keeps advancing when the transport is stopped.
/// Phase is measured in beats within [0, quantum).
struct BeatSnapshot {
    std::chrono::microseconds time{};
    double bpm = 120;
    double beat = 0;
    double phase = 0;
    double quantum = 4;
    bool playing = false;
    std::chrono::microseconds transportTime{}; ///< Last start/stop change.

    /// Linear projection within an audio buffer at the captured tempo.
    double beatAtFrame(double frame, double sampleRate) const noexcept {
        return beat + frame * bpm / (60.0 * sampleRate);
    }
};

/// Share one clock between one control/UI thread and one audio callback.
/// Create and destroy on the control thread, outside the audio callback.
class MGFX_API BeatClock {
public:
    using Time = std::chrono::microseconds;
    explicit BeatClock(double bpm = 120);
    ~BeatClock();
    BeatClock(const BeatClock&) = delete;
    BeatClock& operator=(const BeatClock&) = delete;

    /// Monotonic time in this clock's domain. Safe on either thread.
    Time now() const noexcept;

    /// Audio thread only. Supply the estimated presentation time of the first frame.
    BeatSnapshot captureAudio(Time at, double quantum = 4) noexcept;

    /// Control/UI thread only. Use now() plus any known display latency.
    BeatSnapshot capture(Time at, double quantum = 4) const;
    bool setTempo(double bpm); ///< Accepts 20 through 999 BPM.
    void setPlaying(bool playing);

    /// Network and start/stop synchronization are independent and initially off.
    bool setLinkEnabled(bool enabled);
    bool linkEnabled() const;
    size_t numPeers() const;
    bool setStartStopSync(bool enabled);
    bool startStopSync() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx