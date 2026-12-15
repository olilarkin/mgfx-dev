// VideoPlayer on AVFoundation (macOS, iOS): AVPlayer owns decoding, audio
// output and the clock; AVPlayerItemVideoOutput hands over BGRA frames.
#include <mgfx/mgfx_video.h>
#include "include/core/SkImage.h"
#include "include/core/SkPixmap.h"

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#include <mach/mach_time.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <memory>
#include <mutex>

#if !__has_feature(objc_arc)
#error "mgfx_video_avfoundation.mm requires ARC (-fobjc-arc)"
#endif

namespace mgfx {
namespace {

std::string describe(NSError* error, const char* fallback) {
    if (!error) return fallback;
    std::string text = error.localizedDescription.UTF8String ?: fallback;
    if (NSString* reason = error.localizedFailureReason) text += std::string(": ") + reason.UTF8String;
    return text;
}

// Filled in by AVFoundation's loading queue, read by the player's thread.
struct Loading {
    std::mutex mutex;
    bool done = false;
    std::string error;
    AVVideoComposition* composition = nil;  // Set when the track must be rotated.

    void finish(std::string message, AVVideoComposition* orientation) {
        std::lock_guard lock(mutex);
        error = std::move(message);
        composition = orientation;
        done = true;
    }
};

double seconds(CMTime time) {
    return CMTIME_IS_NUMERIC(time) ? std::max(0.0, CMTimeGetSeconds(time)) : 0.0;
}

} // namespace

struct VideoPlayer::Impl {
    std::shared_ptr<Loading> loading;
    std::shared_ptr<std::atomic<bool>> reachedEnd = std::make_shared<std::atomic<bool>>(false);
    AVURLAsset* asset = nil;
    AVPlayer* player = nil;
    AVPlayerItem* item = nil;
    AVPlayerItemVideoOutput* output = nil;
    id endObserver = nil;
    sk_sp<SkImage> frame;
    std::string error;
    bool loaded = false;
    bool paused = true;
    bool ended = false;
    bool looping = false;
    float volume = 1;
    double position = 0;
    double duration = 0;

    ~Impl() {
        @autoreleasepool {
            if (endObserver) [NSNotificationCenter.defaultCenter removeObserver:endObserver];
            [player pause];
            [player replaceCurrentItemWithPlayerItem:nil];
            [asset cancelLoading];
        }
    }

    // Wait for the asynchronous track checks, then build the player.
    bool start() {
        AVVideoComposition* composition = nil;
        {
            std::lock_guard lock(loading->mutex);
            if (!loading->done) return false;
            if (!loading->error.empty()) {
                error = loading->error;
                return false;
            }
            composition = loading->composition;
        }
        item = [AVPlayerItem playerItemWithAsset:asset];
        item.videoComposition = composition;
        // IOSurface-backed buffers, so a GPU upload path can share them later.
        NSDictionary* attributes = @{
            (id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
            (id)kCVPixelBufferIOSurfacePropertiesKey: @{},
        };
        output = [[AVPlayerItemVideoOutput alloc] initWithPixelBufferAttributes:attributes];
        [item addOutput:output];
        player = [AVPlayer playerWithPlayerItem:item];
        // The player keeps the last frame at the end; update() pauses or loops.
        player.actionAtItemEnd = AVPlayerActionAtItemEndNone;
        player.volume = volume;
        auto flag = reachedEnd;
        endObserver = [NSNotificationCenter.defaultCenter
            addObserverForName:AVPlayerItemDidPlayToEndTimeNotification
                        object:item
                         queue:nil
                    usingBlock:^(NSNotification*) { flag->store(true); }];
        if (!paused) [player play];
        return true;
    }

    void seekTo(double target) {
        [item seekToTime:CMTimeMakeWithSeconds(target, 90000)
            toleranceBefore:kCMTimeZero
             toleranceAfter:kCMTimeZero
          completionHandler:nil];
        position = target;
    }

    bool takeFrame() {
        CMTime time = [output itemTimeForMachAbsoluteTime:static_cast<int64_t>(mach_absolute_time())];
        if (!CMTIME_IS_VALID(time) || ![output hasNewPixelBufferForItemTime:time]) return false;
        CVPixelBufferRef buffer = [output copyPixelBufferForItemTime:time itemTimeForDisplay:nullptr];
        if (!buffer) return false;
        if (CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
            CVPixelBufferRelease(buffer);
            return false;
        }
        auto info = SkImageInfo::Make(static_cast<int>(CVPixelBufferGetWidth(buffer)),
                                      static_cast<int>(CVPixelBufferGetHeight(buffer)),
                                      kBGRA_8888_SkColorType, kOpaque_SkAlphaType);
        SkPixmap pixels(info, CVPixelBufferGetBaseAddress(buffer), CVPixelBufferGetBytesPerRow(buffer));
        auto release = [](const void*, void* context) {
            auto locked = static_cast<CVPixelBufferRef>(context);
            CVPixelBufferUnlockBaseAddress(locked, kCVPixelBufferLock_ReadOnly);
            CVPixelBufferRelease(locked);
        };
        // The image shares the buffer's memory; Skia releases it with the image.
        auto image = SkImages::RasterFromPixmap(pixels, release, buffer);
        if (!image) {
            release(nullptr, buffer);
            error = "Cannot create video frame";
            return false;
        }
        frame = std::move(image);
        return true;
    }
};

VideoPlayer::VideoPlayer() : impl_(std::make_unique<Impl>()) {}
VideoPlayer::~VideoPlayer() = default;

void VideoPlayer::close() {
    impl_ = std::make_unique<Impl>();
}

bool VideoPlayer::open(const std::string& path, bool autoplay) {
    @autoreleasepool {
        close();
        auto& p = *impl_;
        std::error_code ec;
        auto file = std::filesystem::absolute(std::u8string(path.begin(), path.end()), ec);
        if (ec || !std::filesystem::is_regular_file(file, ec)) {
            p.error = "Cannot open video file: " + path;
            return false;
        }
        auto utf8 = file.u8string();
        NSString* filePath = [NSString stringWithUTF8String:reinterpret_cast<const char*>(utf8.c_str())];
        if (!filePath) {
            p.error = "Cannot open video file: " + path;
            return false;
        }
        p.asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:filePath]
                                      options:@{AVURLAssetPreferPreciseDurationAndTimingKey: @YES}];
        p.loading = std::make_shared<Loading>();
        p.paused = !autoplay;

        auto loading = p.loading;
        AVURLAsset* asset = p.asset;
        [asset loadTracksWithMediaType:AVMediaTypeVideo
                     completionHandler:^(NSArray<AVAssetTrack*>* tracks, NSError* loadError) {
            if (!tracks) return loading->finish(describe(loadError, "Cannot read video file"), nil);
            if (tracks.count == 0) return loading->finish("No playable video track", nil);
            // Phones record portrait video as landscape frames plus a rotation.
            if (CGAffineTransformIsIdentity(tracks.firstObject.preferredTransform))
                return loading->finish({}, nil);
            [AVVideoComposition videoCompositionWithPropertiesOfAsset:asset
                                                     completionHandler:^(AVVideoComposition* composition, NSError* compositionError) {
                loading->finish(composition ? std::string() : describe(compositionError, "Cannot orient video"),
                                composition);
            }];
        }];
        return true;
    }
}

bool VideoPlayer::update() {
    @autoreleasepool {
        auto& p = *impl_;
        if (!p.loading || !p.error.empty()) return false;
        if (!p.player && !p.start()) return false;

        if (p.item.status == AVPlayerItemStatusFailed) {
            p.error = describe(p.item.error, "Cannot play video");
            [p.player pause];
            return false;
        }
        if (p.item.status != AVPlayerItemStatusReadyToPlay) return false;
        p.loaded = true;
        p.duration = seconds(p.item.duration);

        if (p.reachedEnd->exchange(false)) {
            if (p.looping && !p.paused) {
                p.seekTo(0);
            } else {
                [p.player pause];
                p.ended = true;
            }
        }
        if (!p.ended) p.position = seconds(p.item.currentTime);
        if (p.duration > 0) p.position = std::min(p.position, p.duration);
        return p.takeFrame();
    }
}

SkImage* VideoPlayer::frame() const { return impl_->frame.get(); }
const std::string& VideoPlayer::error() const { return impl_->error; }
bool VideoPlayer::isPaused() const { return impl_->paused || impl_->ended; }
bool VideoPlayer::ended() const { return impl_->ended; }
double VideoPlayer::position() const { return impl_->position; }
double VideoPlayer::duration() const { return impl_->duration; }

void VideoPlayer::play() {
    auto& p = *impl_;
    if (!p.loading || !p.error.empty()) return;
    if (p.ended && !seek(0)) return;
    p.paused = false;
    [p.player play];
}

void VideoPlayer::pause() {
    auto& p = *impl_;
    if (!p.loading) return;
    p.paused = true;
    [p.player pause];
}

bool VideoPlayer::seek(double target) {
    auto& p = *impl_;
    if (!p.loaded || !std::isfinite(target)) return false;
    target = std::max(0.0, target);
    if (p.duration > 0) target = std::min(target, p.duration);
    p.reachedEnd->store(false);
    p.ended = false;
    p.seekTo(target);
    return true;
}

void VideoPlayer::setLooping(bool enabled) {
    impl_->looping = enabled;
}

void VideoPlayer::setVolume(double volume) {
    auto& p = *impl_;
    if (!std::isfinite(volume)) return;
    p.volume = static_cast<float>(std::clamp(volume, 0.0, 1.0));
    p.player.volume = p.volume;
}

} // namespace mgfx
