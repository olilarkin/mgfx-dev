#include "bridge.h"
#include <jsengine/context.h>
#include <jsengine/engine.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <span>
#include <vector>

using GraphPtr = std::unique_ptr<Graph, decltype(&wa_destroy)>;
using Clock = std::chrono::steady_clock;
constexpr uint32_t rate = 48000;

static GraphPtr build(const char* script) {
    GraphPtr graph(wa_create(rate), wa_destroy);
    using Context = jsengine::Context;
    using Value = jsengine::Value;
    using Args = std::span<const Value>;
    std::vector<bool> started{false};
    auto validId = [&](double id) {
        return id >= 0 && id < started.size() && std::floor(id) == id;
    };
    auto engine = jsengine::createEngine();
    auto js = engine->createContext();
    js->setGlobal("node", js->function("node", [&](Context& c, Value, Args a) {
        if (a.size() != 1) return c.throwError("node expects one argument");
        started.push_back(false);
        return c.number(wa_node(graph.get(), a[0].toBoolean()));
    }));
    js->setGlobal("connect", js->function("connect", [&](Context& c, Value, Args a) {
        if (a.size() != 2) return c.throwError("connect expects two handles");
        double src = a[0].toNumber(), dst = a[1].toNumber();
        if (!validId(src) || !validId(dst) || src == dst ||
            !wa_connect(graph.get(), uint32_t(src), uint32_t(dst)))
            return c.throwError("Invalid connection");
        return c.undefined();
    }));
    js->setGlobal("param", js->function("param", [&](Context& c, Value, Args a) {
        if (a.size() != 4) return c.throwError("Invalid automation arguments");
        double id = a[0].toNumber(), time = a[2].toNumber();
        float value = static_cast<float>(a[1].toNumber());
        if (!validId(id) || !std::isfinite(value) || !(time >= 0 && time <= 3600) ||
            !wa_param(graph.get(), uint32_t(id), value, time, a[3].toBoolean()))
            return c.throwError("Invalid automation");
        return c.undefined();
    }));
    js->setGlobal("schedule", js->function("schedule", [&](Context& c, Value, Args a) {
        if (a.size() != 3) return c.throwError("Invalid schedule arguments");
        double id = a[0].toNumber(), time = a[1].toNumber();
        bool start = a[2].toBoolean();
        if (!validId(id) || !(time >= 0 && time <= 3600) ||
            started[uint32_t(id)] == start || !wa_schedule(graph.get(), uint32_t(id), time, start))
            return c.throwError("Invalid start/stop");
        started[uint32_t(id)] = true;
        return c.undefined();
    }));
    for (const char* path : {"api.js", script}) {
        std::ifstream input(path);
        if (!input) throw std::runtime_error(std::string("Cannot open ") + path);
        std::string source(std::istreambuf_iterator<char>{input}, {});
        js->eval(source, path);
        if (js->hasException()) throw std::runtime_error(js->getExceptionMessage());
    }
    return graph;
}

// PCM16 mono WAV, independent of host byte order.
static void save(const char* path, const std::vector<float>& audio) {
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    auto put = [&](uint32_t value, int bytes = 4) {
        for (int i = 0; i < bytes; ++i) out.put(char((value >> (i * 8)) & 255));
    };
    const auto bytes = uint32_t(audio.size() * 2);
    out << "RIFF"; put(36 + bytes); out << "WAVEfmt "; put(16);
    put(1, 2); put(1, 2); put(rate); put(rate * 2); put(2, 2); put(16, 2);
    out << "data"; put(bytes);
    for (float sample : audio)
        put(uint16_t(std::lround(32767 * std::clamp(sample, -1.f, 1.f))), 2);
}

#ifdef WA_STREAM
bool streamGraph(Graph*, std::span<const float>, int);
#endif

int main(int argc, char** argv) try {
    bool play = false;
#ifdef WA_STREAM
    play = argc == 4 && std::string(argv[3]) == "--play";
#endif
    if (argc != 3 && !play) {
        std::cerr << "Usage: wa_lab|wa_rust script.js output.wav [--play] (run from build directory)\n";
        return 2;
    }
    constexpr std::array<uint32_t, 7> sizes{17, 64, 127, 128, 191, 256, 511};
    std::vector<float> audio(2 * rate), reference(audio.size());
    std::vector<double> timings;
    double maxError = 0, peak = 0;
    for (int trial = 0; trial < 2; ++trial) {
        auto graph = build(argv[1]);
        auto& dst = trial ? audio : reference;
        size_t block = 0;
        for (size_t pos = 0; pos < dst.size(); ++block) {
            uint32_t frames = trial ? sizes[block % sizes.size()] : 128;
            frames = std::min(frames, uint32_t(dst.size() - pos));
            auto begin = Clock::now();
            if (!wa_render(graph.get(), dst.data() + pos, frames)) return 3;
            auto us = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
            if (trial && block > 0) timings.push_back(us);
            pos += frames;
        }
    }
    for (size_t i = 0; i < audio.size(); ++i) {
        if (!std::isfinite(audio[i]) || !std::isfinite(reference[i])) return 4;
        maxError = std::max(maxError, std::abs(double(audio[i]) - reference[i]));
        peak = std::max(peak, std::abs(double(audio[i])));
    }
    save(argv[2], audio);
    std::sort(timings.begin(), timings.end());
    std::cout << "peak=" << peak << " block_error=" << maxError
              << " median_us=" << timings[timings.size()/2]
              << " p99_us=" << timings[timings.size()*99/100]
              << " max_us=" << timings.back() << '\n';
    if (peak == 0 || maxError >= 1e-5) return 5;
#ifdef WA_STREAM
    if (play && !streamGraph(build(argv[1]).get(), reference, rate)) return 6;
#endif
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
