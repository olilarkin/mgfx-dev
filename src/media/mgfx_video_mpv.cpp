#include <mgfx/mgfx_video.h>
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include <mpv/client.h>
#include <mpv/render.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace mgfx {

struct VideoPlayer::Impl {
    enum Property : uint64_t { Position = 1, Duration, EndOfFile };
    mpv_handle* player = nullptr;
    mpv_render_context* renderer = nullptr;
    sk_sp<SkImage> frame;
    std::string error;
    bool loaded = false;
    bool paused = true;
    bool ended = false;
    double position = 0;
    double duration = 0;

    ~Impl() {
        if (renderer) mpv_render_context_free(renderer);
        if (player) mpv_terminate_destroy(player);
    }

    bool check(int result) {
        if (result >= 0) return true;
        error = mpv_error_string(result);
        return false;
    }

    bool render() {
        // Display dimensions account for non-square pixels.
        int64_t w = 0, h = 0;
        if (mpv_get_property(player, "dwidth", MPV_FORMAT_INT64, &w) < 0 ||
            mpv_get_property(player, "dheight", MPV_FORMAT_INT64, &h) < 0)
            return false;
        if (w <= 0 || h <= 0 || w > 16384 || h > 16384 || w * h > 8192 * 8192) {
            error = "Unsupported video dimensions";
            return false;
        }

        int size[] = {static_cast<int>(w), static_cast<int>(h)};
        size_t stride = (static_cast<size_t>(w) * 4 + 63) & ~size_t{63};
        auto pixels = SkData::MakeUninitialized(stride * static_cast<size_t>(h));
        char format[] = "bgr0";
        int block = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_SW_SIZE, size},
            {MPV_RENDER_PARAM_SW_FORMAT, format},
            {MPV_RENDER_PARAM_SW_STRIDE, &stride},
            {MPV_RENDER_PARAM_SW_POINTER, pixels->writable_data()},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
            {}
        };
        if (!check(mpv_render_context_render(renderer, params))) return false;

        // mpv leaves the fourth byte undefined. Skia may sample it as alpha
        // when uploading to a GPU texture, so make it explicitly opaque.
        auto* bytes = static_cast<unsigned char*>(pixels->writable_data());
        for (int y = 0; y < size[1]; ++y, bytes += stride)
            for (int x = 0; x < size[0]; ++x) bytes[4 * x + 3] = 255;

        auto info = SkImageInfo::Make(size[0], size[1], kBGRA_8888_SkColorType, kOpaque_SkAlphaType);
        frame = SkImages::RasterFromData(info, std::move(pixels), stride);
        if (!frame) error = "Cannot create video frame";
        return !!frame;
    }
};

VideoPlayer::VideoPlayer() : impl_(std::make_unique<Impl>()) {}
VideoPlayer::~VideoPlayer() = default;

void VideoPlayer::close() {
    impl_ = std::make_unique<Impl>();
}

bool VideoPlayer::open(const std::string& path, bool autoplay) {
    close();
    auto& p = *impl_;
    std::error_code ec;
    auto file = std::filesystem::absolute(std::u8string(path.begin(), path.end()), ec);
    if (ec || !std::filesystem::is_regular_file(file, ec)) {
        p.error = "Cannot open video file: " + path;
        return false;
    }

    p.player = mpv_create();
    if (!p.player) {
        p.error = "Cannot create libmpv player";
        return false;
    }
    auto option = [&](const char* name, const char* value) {
        return p.check(mpv_set_option_string(p.player, name, value));
    };
    if (!option("vo", "libmpv") || !option("keep-open", "yes") ||
        !option("pause", autoplay ? "no" : "yes") || !option("audio-display", "no") ||
        !option("sub-auto", "no") || !option("ytdl", "no") ||
        !p.check(mpv_initialize(p.player))) return false;

    char api[] = MPV_RENDER_API_TYPE_SW;
    mpv_render_param params[] = {{MPV_RENDER_PARAM_API_TYPE, api}, {}};
    if (!p.check(mpv_render_context_create(&p.renderer, p.player, params))) return false;
    // Let mpv queue clock updates instead of synchronously querying the
    // playback thread on every display refresh.
    if (!p.check(mpv_observe_property(p.player, Impl::Position, "time-pos", MPV_FORMAT_DOUBLE)) ||
        !p.check(mpv_observe_property(p.player, Impl::Duration, "duration", MPV_FORMAT_DOUBLE)) ||
        !p.check(mpv_observe_property(p.player, Impl::EndOfFile, "eof-reached", MPV_FORMAT_FLAG))) return false;
    p.paused = !autoplay;
    auto utf8 = file.u8string();
    const char* command[] = {"loadfile", reinterpret_cast<const char*>(utf8.c_str()), nullptr};
    return p.check(mpv_command(p.player, command));
}

bool VideoPlayer::update() {
    auto& p = *impl_;
    if (!p.renderer || !p.error.empty()) return false;
    for (;;) {
        auto* event = mpv_wait_event(p.player, 0);
        if (event->event_id == MPV_EVENT_NONE) break;
        if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
            const auto* prop = static_cast<mpv_event_property*>(event->data);
            if (!prop->data) continue;
            if (event->reply_userdata == Impl::Position) p.position = *static_cast<double*>(prop->data);
            if (event->reply_userdata == Impl::Duration) p.duration = *static_cast<double*>(prop->data);
            if (event->reply_userdata == Impl::EndOfFile) {
                p.ended = *static_cast<int*>(prop->data) != 0;
                if (p.ended) p.paused = true; // keep-open pauses at EOF
            }
        }
        if (event->event_id == MPV_EVENT_END_FILE) {
            const auto* end = static_cast<mpv_event_end_file*>(event->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR) return p.check(end->error);
            p.ended = true;
            return false;
        }
        if (event->event_id == MPV_EVENT_FILE_LOADED) {
            int64_t track = 0;
            if (mpv_get_property(p.player, "vid", MPV_FORMAT_INT64, &track) < 0 || track <= 0) {
                p.error = "No playable video track";
                mpv_command_string(p.player, "stop");
                return false;
            }
            p.loaded = true;
        }
    }
    if (!p.loaded) return false;
    if (!(mpv_render_context_update(p.renderer) & MPV_RENDER_UPDATE_FRAME)) return false;
    if (p.render()) return true;
    if (!p.error.empty()) mpv_command_string(p.player, "stop");
    return false;
}

SkImage* VideoPlayer::frame() const { return impl_->frame.get(); }
const std::string& VideoPlayer::error() const { return impl_->error; }
bool VideoPlayer::isPaused() const { return impl_->paused || impl_->ended; }
bool VideoPlayer::ended() const { return impl_->ended; }
double VideoPlayer::position() const { return impl_->position; }
double VideoPlayer::duration() const { return impl_->duration; }

void VideoPlayer::play() {
    auto& p = *impl_;
    if (p.ended && !seek(0)) return;
    if (p.renderer && p.check(mpv_set_property_string(p.player, "pause", "no"))) p.paused = false;
}

void VideoPlayer::pause() {
    auto& p = *impl_;
    if (p.renderer && p.check(mpv_set_property_string(p.player, "pause", "yes"))) p.paused = true;
}

bool VideoPlayer::seek(double seconds) {
    auto& p = *impl_;
    if (!p.loaded || !std::isfinite(seconds)) return false;
    seconds = std::max(0.0, seconds);
    if (p.duration > 0) seconds = std::min(seconds, p.duration);
    if (mpv_set_property(p.player, "time-pos", MPV_FORMAT_DOUBLE, &seconds) < 0) return false;
    p.ended = false;
    return true;
}

void VideoPlayer::setLooping(bool enabled) {
    auto& p = *impl_;
    if (p.renderer) p.check(mpv_set_property_string(p.player, "loop-file", enabled ? "inf" : "no"));
}

void VideoPlayer::setVolume(double volume) {
    auto& p = *impl_;
    if (!p.renderer || !std::isfinite(volume)) return;
    double percent = std::clamp(volume, 0.0, 1.0) * 100;
    p.check(mpv_set_property(p.player, "volume", MPV_FORMAT_DOUBLE, &percent));
}

} // namespace mgfx
