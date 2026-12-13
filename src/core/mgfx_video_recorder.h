#pragma once

#include "mgfx_context.h"
#include "mgfx_log.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace mgfx::detail {

inline bool hasExtension(const std::string& path, const char* ext) {
    if (path.length() < strlen(ext)) return false;
    std::string lower = path.substr(path.length() - strlen(ext));
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower == ext;
}

// Video recording helper class for piping frames to ffmpeg
class VideoRecorderInternal {
public:
    VideoRecorderInternal() = default;
    ~VideoRecorderInternal() { stop(); }

    bool start(const RunOptions& options, int width, int height, WGPUTextureFormat format) {
        if (recording_) return false;
        if (options.videoPath.empty()) return false;
        if (width <= 0 || height <= 0) return false;

        width_ = width;
        height_ = height;
        format_ = format;
        outputPath_ = options.videoPath;
        fps_ = options.videoFPS > 0 ? options.videoFPS : 60;
        targetFrames_ = options.maxFrames;
        lastProgressPct_ = -1;

        std::string cmd = buildCommand(options);
        log::info("VideoRecorder: Starting ffmpeg with command:\n  {}", cmd);

#ifdef _WIN32
        pipe_ = _popen(cmd.c_str(), "wb");
#else
        pipe_ = popen(cmd.c_str(), "w");
#endif

        if (!pipe_) {
            log::error("VideoRecorder: Failed to start ffmpeg. Make sure ffmpeg is installed and in PATH.");
            return false;
        }

        recording_ = true;
        frameCount_ = 0;
        int outW = (options.videoScale > 1) ? width_ / options.videoScale : width_;
        int outH = (options.videoScale > 1) ? height_ / options.videoScale : height_;
        log::info("VideoRecorder: Recording to {} at {}x{}, {} fps", outputPath_, outW, outH, fps_);
        return true;
    }

    bool writeFrame(const uint8_t* pixels, size_t rowBytes) {
        if (!recording_ || !pipe_) return false;

        size_t expectedRowBytes = static_cast<size_t>(width_) * 4;
        for (int y = 0; y < height_; ++y) {
            const uint8_t* row = pixels + static_cast<size_t>(y) * rowBytes;
            size_t written = fwrite(row, 1, expectedRowBytes, pipe_);
            if (written != expectedRowBytes) {
                log::error("VideoRecorder: Failed to write frame data");
                return false;
            }
        }
        frameCount_++;

        // Report progress every 5% or every 60 frames (whichever is more frequent)
        if (targetFrames_ > 0) {
            int pct = (frameCount_ * 100) / targetFrames_;
            int progressInterval = std::max(1, targetFrames_ / 20);  // 5% intervals
            if (pct != lastProgressPct_ && (frameCount_ % progressInterval == 0 || frameCount_ == targetFrames_)) {
                float duration = static_cast<float>(frameCount_) / static_cast<float>(fps_);
                float totalDuration = static_cast<float>(targetFrames_) / static_cast<float>(fps_);
                printf("\rVideoRecorder: %d/%d frames (%d%%) - %.1fs/%.1fs   ",
                       frameCount_, targetFrames_, pct, duration, totalDuration);
                fflush(stdout);
                lastProgressPct_ = pct;
            }
        } else if (frameCount_ % 60 == 0) {
            // No target, just report frame count every second
            float duration = static_cast<float>(frameCount_) / static_cast<float>(fps_);
            printf("\rVideoRecorder: %d frames (%.1fs)   ", frameCount_, duration);
            fflush(stdout);
        }

        return true;
    }

    void stop() {
        if (!recording_) return;

        if (pipe_) {
#ifdef _WIN32
            _pclose(pipe_);
#else
            pclose(pipe_);
#endif
            pipe_ = nullptr;
        }

        recording_ = false;

        // Clear progress line and print final output
        printf("\r                                                                        \r");
        auto absPath = std::filesystem::absolute(outputPath_);
        printf("VIDEO:%s\n", absPath.string().c_str());
        fflush(stdout);
        log::info("VideoRecorder: Finished recording {} frames to {}", frameCount_, outputPath_);
    }

    bool isRecording() const { return recording_; }
    int frameCount() const { return frameCount_; }

private:
    std::string detectCodec() const {
        if (hasExtension(outputPath_, ".mp4") || hasExtension(outputPath_, ".m4v")) return "libx264";
        if (hasExtension(outputPath_, ".webm")) return "libvpx-vp9";
        if (hasExtension(outputPath_, ".mkv")) return "libx264";
        if (hasExtension(outputPath_, ".mov")) return "libx264";
        return "libx264";
    }

    std::string buildCommand(const RunOptions& options) const {
        std::string cmd = "ffmpeg -y -f rawvideo -pix_fmt ";

        // Input pixel format
        switch (format_) {
            case WGPUTextureFormat_RGBA8Unorm:
            case WGPUTextureFormat_RGBA8UnormSrgb:
                cmd += "rgba";
                break;
            default:
                cmd += "bgra";
                break;
        }

        cmd += " -s " + std::to_string(width_) + "x" + std::to_string(height_);
        cmd += " -r " + std::to_string(fps_);
        cmd += " -i -";

        // Scale down for HiDPI (e.g., scale=2 halves dimensions for Retina)
        if (options.videoScale > 1) {
            int outW = width_ / options.videoScale;
            int outH = height_ / options.videoScale;
            cmd += " -vf scale=" + std::to_string(outW) + ":" + std::to_string(outH) + ":flags=lanczos";
        }

        std::string codec = options.videoCodec.empty() ? detectCodec() : options.videoCodec;
        cmd += " -c:v " + codec;

        if (codec == "libx264" || codec == "libx265") {
            if (options.videoBitrate > 0) {
                cmd += " -b:v " + std::to_string(options.videoBitrate) + "k";
            } else {
                cmd += " -crf 18";
            }
            cmd += " -preset fast";
        } else if (codec == "libvpx-vp9") {
            if (options.videoBitrate > 0) {
                cmd += " -b:v " + std::to_string(options.videoBitrate) + "k";
            } else {
                cmd += " -crf 30 -b:v 0";
            }
        }

        std::string pixFmt = options.videoPixelFormat.empty() ? "yuv420p" : options.videoPixelFormat;
        cmd += " -pix_fmt " + pixFmt;
        cmd += " \"" + outputPath_ + "\"";

#ifndef _WIN32
        cmd += " 2>/dev/null";
#else
        cmd += " 2>NUL";
#endif

        return cmd;
    }

    FILE* pipe_ = nullptr;
    bool recording_ = false;
    int frameCount_ = 0;
    int targetFrames_ = 0;
    int lastProgressPct_ = -1;
    int width_ = 0;
    int height_ = 0;
    int fps_ = 60;
    std::string outputPath_;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

} // namespace mgfx::detail
