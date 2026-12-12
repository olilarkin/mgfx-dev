#include "bridge.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <iostream>
#include <span>

namespace {
struct Playback {
    Graph* graph;
    std::span<const float> reference;
    size_t position = 0;
    unsigned callbacks = 0;
    float error = 0;
    std::atomic<int> state{0};
};

void SDLCALL pull(void* data, SDL_AudioStream* stream, int bytes, int) {
    auto& p = *static_cast<Playback*>(data);
    if (p.state.load() || bytes <= 0) return;
    ++p.callbacks;
    float scratch[1024];
    size_t count = std::min(p.reference.size() - p.position, size_t(bytes) / sizeof(float));
    while (count) {
        const auto n = static_cast<uint32_t>(std::min(count, std::size(scratch)));
        if (!wa_render(p.graph, scratch, n)) { p.state = -1; return; }
        for (uint32_t i = 0; i < n; ++i) {
            if (!std::isfinite(scratch[i])) { p.state = -1; return; }
            p.error = std::max(p.error, std::abs(scratch[i] - p.reference[p.position + i]));
        }
        if (!SDL_PutAudioStreamData(stream, scratch, int(n * sizeof(float)))) {
            p.state = -1;
            return;
        }
        p.position += n;
        count -= n;
    }
    if (p.position == p.reference.size()) p.state = 1;
}
} // namespace

bool streamGraph(Graph* graph, std::span<const float> reference, int rate) {
    if (!SDL_Init(SDL_INIT_AUDIO)) {
        std::cerr << SDL_GetError() << '\n';
        return false;
    }
    Playback p{graph, reference};
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, rate};
    auto* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, pull, &p);
    if (stream && SDL_ResumeAudioStreamDevice(stream)) {
        const auto limit = SDL_GetTicks() + 7000;
        while (!p.state.load() && SDL_GetTicks() < limit) SDL_Delay(5);
        if (p.state == 1) SDL_Delay(100);
    }
    if (p.state != 1) std::cerr << "SDL callback failed or timed out: " << SDL_GetError() << '\n';
    if (stream) SDL_DestroyAudioStream(stream);
    std::cout << "driver=" << SDL_GetCurrentAudioDriver() << " callbacks=" << p.callbacks
              << " frames=" << p.position << " stream_error=" << p.error << '\n';
    SDL_Quit();
    return p.state == 1 && p.error < 1e-5f;
}
