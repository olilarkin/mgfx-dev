#pragma once

#include "mgfx_types.h"
#include <memory>
#include <string>

class SkImage;

namespace mgfx {

/// Movie playback (MGFX_ENABLE_VIDEO): AVFoundation on macOS and iOS, libmpv on
/// Windows and Linux. Use from one thread.
/// The backend owns audio output and the playback clock.
class MGFX_API VideoPlayer {
public:
    VideoPlayer();
    ~VideoPlayer();
    VideoPlayer(const VideoPlayer&) = delete;
    VideoPlayer& operator=(const VideoPlayer&) = delete;

    /// Start loading a local UTF-8 path. Success means the request was accepted.
    /// Call update() even while paused to receive frames and asynchronous errors.
    bool open(const std::string& path, bool autoplay = true);
    void close();
    bool update();  ///< True when a new frame was published.
    const std::string& error() const;

    /// Borrowed until the next update/open/close. Use sk_ref_sp to retain it.
    SkImage* frame() const;
    bool isPaused() const;
    bool ended() const;
    double position() const;  ///< Seconds, zero before loading.
    double duration() const;  ///< Seconds, zero if unknown.

    void play();  ///< Restarts after end of file.
    void pause();
    bool seek(double seconds);  ///< Absolute, asynchronous. Requires a loaded file.
    void setLooping(bool enabled);
    void setVolume(double volume);  ///< 0 (silent) to 1 (full).

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
