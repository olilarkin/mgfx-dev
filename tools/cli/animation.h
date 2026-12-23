#pragma once

#include "bundle.h"
#include "diagnostics.h"
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_timer.h>
#include <include/core/SkPixmap.h>
#include <csignal>
#include <vector>

namespace mgfx_cli {

// Keep the old file intact until both the sketch and the encoder finish.
class Animation {
    fs::path output;
    bundle::TempDirectory temp;
    fs::path movie;
    SkImageInfo info;
    std::vector<uint8_t> pixels;
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process{nullptr, SDL_DestroyProcess};
    SDL_IOStream* input = nullptr;

public:
    Animation(const std::string& path, int width, int height, int fps)
        : output(fs::absolute(path)), temp(output.parent_path()), movie(temp.path / output.filename()),
          info(SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType)),
          pixels(info.computeMinByteSize()) {
        auto size = std::to_string(width) + "x" + std::to_string(height);
        auto rate = std::to_string(fps);
        auto name = movie.string();
        std::vector<const char*> args{"ffmpeg", "-nostdin", "-loglevel", "error", "-f", "rawvideo",
            "-pix_fmt", "rgba", "-s", size.c_str(), "-r", rate.c_str(), "-i", "pipe:0", "-an"};
        if (output.extension() == ".mp4")
            args.insert(args.end(), {"-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-c:v", "libx264", "-pix_fmt", "yuv420p"});
        args.insert(args.end(), {name.c_str(), nullptr});
        const auto props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
        if (jsonDiagnostics())
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
        process.reset(SDL_CreateProcessWithProperties(props));
        SDL_DestroyProperties(props);
        if (!process || !(input = SDL_GetProcessInput(process.get())))
            throw std::runtime_error("Cannot launch ffmpeg. Check PATH and encoder installation.");
#ifndef _WIN32
        std::signal(SIGPIPE, SIG_IGN);
#endif
    }

    ~Animation() {
        if (input) {
            SDL_CloseIO(input);
            SDL_WaitProcess(process.get(), true, nullptr);
        }
    }

    void append(const SkPixmap& image) {
        if (!image.readPixels(info, pixels.data(), info.minRowBytes()))
            throw std::runtime_error("Cannot convert animation frame");
        size_t offset = 0;
        while (offset < pixels.size()) {
            auto n = SDL_WriteIO(input, pixels.data() + offset, pixels.size() - offset);
            if (n) offset += n;
            else if (SDL_GetIOStatus(input) == SDL_IO_STATUS_NOT_READY) SDL_Delay(1);
            else throw std::runtime_error("ffmpeg stopped reading frames");
        }
    }

    void finish() {
        int code = -1;
        const bool closed = SDL_CloseIO(std::exchange(input, nullptr));
        if (!SDL_WaitProcess(process.get(), true, &code) || !closed || code != 0)
            throw std::runtime_error("ffmpeg failed to encode " + output.string());
        fs::rename(movie, output);
    }
};
}
