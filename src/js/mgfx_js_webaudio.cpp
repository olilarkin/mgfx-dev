#include "mgfx_audio_decode.h"
#include "mgfx_rtsan.h"
#include <jsengine/jsengine.h>
#include <SDL3/SDL.h>
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <LabSound/LabSound.h>
#include <LabSound/core/AudioBus.h>
#include <LabSound/core/AudioNodeInput.h>
#include <LabSound/core/AudioNodeOutput.h>
#include <LabSound/extended/AudioContextLock.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <algorithm>
#include <unordered_map>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace mgfx {
namespace {
using Args = std::span<const jsengine::Value>;
using jsengine::Value;

// Lock for state shared between the UI thread and the render worker. The
// worker only ever try-locks, so it never blocks or makes a syscall on it; the
// UI thread spins (yielding) for at most one render quantum.
class SpinGate {
    std::atomic_bool held{false};
public:
    bool try_lock() noexcept {
        return !held.load(std::memory_order_relaxed) && !held.exchange(true, std::memory_order_acquire);
    }
    void lock() noexcept { while (!try_lock()) std::this_thread::yield(); }
    void unlock() noexcept { held.store(false, std::memory_order_release); }
};

// A worklet owns an isolated JS engine on the render worker. Only copied
// messages and PCM cross the boundary, through mailboxes the worker try-locks.
// After open() a quantum without messages allocates nothing in this glue: PCM
// and control values go through one ArrayBuffer created at open().
struct Worklet final : lab::AudioNode {
    static constexpr int frames = lab::AudioNode::ProcessingSizeInFrames;
    static constexpr int maxInputs = 8;
    static constexpr size_t capacity = 512;
    struct Message {
        std::string json;
        std::vector<std::vector<uint8_t>> buffers;
    };

    // Shared with the UI thread, guarded by mailbox.
    SpinGate mailbox;
    std::vector<std::string> inbox;
    std::vector<Message> outbox;
    std::string outError;

    // UI thread only.
    std::vector<Message> draining;

    // Render worker only.
    std::vector<std::string> receiving;
    std::vector<Message> sending;
    std::string error;
    std::string code;
    int channels;
    bool active = true;
    double* ctl = nullptr;     // [time, input channels, active, frame count]
    float* inputs = nullptr;   // maxInputs + 1 channels of `frames`
    float* outputs = nullptr;  // `channels` channels of `frames`
    std::unique_ptr<jsengine::Engine> engine;
    std::unique_ptr<jsengine::Context> js;
    jsengine::Value io, render, deliver;

    Worklet(lab::AudioContext& ac, int channels, std::string source)
        : AudioNode(ac, {nullptr, nullptr, channels}), code(std::move(source)), channels(channels) {
        addInput(std::make_unique<lab::AudioNodeInput>(this));
        initialize();
        for (auto* v : {&inbox, &receiving}) v->reserve(capacity);
        for (auto* v : {&outbox, &draining, &sending}) v->reserve(capacity);
    }

    const char* name() const override { return "AudioWorklet"; }
    double latencyTime(lab::ContextRenderLock&) const override { return 0; }
    double tailTime(lab::ContextRenderLock&) const override { return 0; }
    bool propagatesSilence(lab::ContextRenderLock&) const override { return false; }
    void reset(lab::ContextRenderLock&) override {}

    void shutdown() {
        active = false;
        ctl = nullptr;
        io = render = deliver = jsengine::Value();
        js.reset();
        engine.reset();
    }

    // Runs on the render worker, outside the realtime section.
    void open() {
        if (js || !active) return;
        try {
            engine = jsengine::createEngine();
            js = engine->createContext();
            js->setGlobal("_send", js->function("_send", [this](jsengine::Context& c, Value, Args args) {
                if (args.empty() || sending.size() >= capacity) return c.undefined();
                Message message{args[0].toString(), {}};
                for (size_t i = 1; i < args.size(); ++i) {
                    size_t size = 0;
                    auto* ptr = static_cast<uint8_t*>(args[i].getArrayBufferData(&size));
                    if (!ptr) return c.undefined();
                    message.buffers.emplace_back(ptr, ptr + size);
                }
                sending.push_back(std::move(message));
                return c.undefined();
            }));
            js->eval(code, "audio-worklet.js");
            std::string().swap(code);
            if (!js->hasException())
                js->eval("_bind(" + std::to_string(channels) + "," + std::to_string(frames) + "," +
                         std::to_string(maxInputs) + ")", "audio-worklet-bind.js");
            if (js->hasException()) {
                error = js->getExceptionMessage();
                active = false;
                return;
            }
            io = js->getGlobal("_io");
            render = js->getGlobal("_render");
            deliver = js->getGlobal("_deliver");
            size_t size = 0;
            auto* base = static_cast<uint8_t*>(io.getArrayBufferData(&size));
            const size_t floats = static_cast<size_t>(maxInputs + 1 + channels) * frames;
            if (!base || size != 64 + floats * sizeof(float)) throw std::runtime_error("Invalid worklet I/O buffer");
            ctl = reinterpret_cast<double*>(base);
            inputs = reinterpret_cast<float*>(base + 64);
            outputs = inputs + static_cast<size_t>(maxInputs + 1) * frames;
        } catch (const std::exception& e) {
            error = e.what();
            active = false;
        }
    }

    // UI thread. Returns [[json, ...buffers], ...] with an optional error.
    Value drain(jsengine::Context& c) {
        std::string failure;
        {
            std::lock_guard lock(mailbox);
            draining.swap(outbox);
            failure.swap(outError);
        }
        auto result = c.array();
        uint32_t index = 0;
        for (const auto& msg : draining) {
            auto parts = c.array();
            parts.setProperty(0u, c.string(msg.json));
            uint32_t i = 1;
            for (const auto& bytes : msg.buffers)
                parts.setProperty(i++, c.newArrayBuffer(bytes.data(), bytes.size()));
            result.setProperty(index++, std::move(parts));
        }
        draining.clear();
        if (!failure.empty()) result.setProperty("error", c.string(failure));
        return result;
    }

    // UI thread.
    bool post(std::string message) {
        std::lock_guard lock(mailbox);
        if (inbox.size() >= capacity) return false;
        inbox.push_back(std::move(message));
        return true;
    }

    // Render worker. If the UI holds the mailbox, try again next quantum.
    void exchange() {
        if (!mailbox.try_lock()) return;
        std::lock_guard lock(mailbox, std::adopt_lock);
        if (receiving.empty() && ctl) receiving.swap(inbox);
        for (auto& msg : sending) {
            if (outbox.size() >= capacity) break;
            outbox.push_back(std::move(msg));
        }
        sending.clear();
        if (!error.empty() && outError.empty()) outError.swap(error);
    }

    void process(lab::ContextRenderLock& r, int count) override {
        auto* out = output(0)->bus(r);
        exchange();
        if (!active || !ctl || count > frames) {
            out->zero();
            if (!active) receiving.clear();
            return;
        }
        try {
            const auto bytes = static_cast<size_t>(count) * sizeof(float);
            auto* in = input(0)->bus(r);
            int connected = 0;
            if (in && input(0)->isConnected()) {
                connected = std::min(in->numberOfChannels(), maxInputs);
                for (int i = 0; i < connected; ++i)
                    std::memcpy(inputs + static_cast<size_t>(i) * frames, in->channel(i)->data(), bytes);
            }
            ctl[0] = r.context()->currentTime();
            ctl[1] = connected;
            ctl[3] = count;
            if (!receiving.empty()) {
                // Messages allocate (JSON) whatever we do; only quanta that carry them pay.
                auto messages = js->array();
                uint32_t index = 0;
                for (auto& msg : receiving) messages.setProperty(index++, js->string(msg));
                receiving.clear();
                Value args[] = {std::move(messages)};
                deliver.call(args);
            }
            if (!js->hasException()) render.callVoid();
            if (!js->hasException()) {
                for (int i = 0; i < out->numberOfChannels() && i < channels; ++i)
                    std::memcpy(out->channel(i)->mutableData(), outputs + static_cast<size_t>(i) * frames, bytes);
                out->clearSilentFlag();
                active = ctl[2] != 0;
                return;
            }
            error = js->getExceptionMessage();
        } catch (const std::exception& e) {
            error = e.what();
        }
        out->zero();
        active = false;
    }
};

struct Microphone {
    SDL_AudioStream* stream = nullptr;
    std::mutex mutex;
    ~Microphone() { stop(); }
    void stop() {
        std::lock_guard lock(mutex);
        if (stream) SDL_DestroyAudioStream(stream);
        stream = nullptr;
    }
    // Bound the queue even when the stream is disconnected or suspended.
    static void SDLCALL onCapture(void*, SDL_AudioStream* input, int, int) {
        constexpr int quarterSecond = 12000 * sizeof(float);
        if (SDL_GetAudioStreamAvailable(input) > quarterSecond) SDL_ClearAudioStream(input);
    }
    void read(float* samples, int count) {
        std::lock_guard lock(mutex);
        std::fill_n(samples, count, 0.f);
        if (!stream) return;
        SDL_GetAudioStreamData(stream, samples, count * static_cast<int>(sizeof(float)));
    }
};

using Inputs = std::unordered_map<int, std::shared_ptr<Microphone>>;

Value decode(jsengine::Context& c, Args args) {
    size_t size = 0;
    auto* data = args.empty() ? nullptr : static_cast<uint8_t*>(args[0].getArrayBufferData(&size));
    if (!data || size < 12) return c.undefined();
    try {
        // decodeAudioData receives bytes without a filename. Sniff the container
        // and share the same CHOC decoders as ResourceManager and SfxEngine.
        AudioData pcm;
        if (!std::memcmp(data, "RIFF", 4)) pcm = audio::decodeWAV(data, size);
        else if (!std::memcmp(data, "OggS", 4)) pcm = audio::decodeOGG(data, size);
        else if (!std::memcmp(data, "fLaC", 4)) pcm = audio::decodeFLAC(data, size);
        else if (!std::memcmp(data, "ID3", 3) || (data[0] == 0xff && (data[1] & 0xe0) == 0xe0))
            pcm = audio::decodeMP3(data, size);
        if (!pcm || pcm.channels > 2 || pcm.samples.size() / pcm.channels > INT_MAX) return c.undefined();
        const int length = static_cast<int>(pcm.samples.size() / pcm.channels);
        auto bus = std::make_unique<lab::AudioBus>(pcm.channels, length);
        bus->setSampleRate(static_cast<float>(pcm.sampleRate));
        for (int i = 0; i < pcm.channels; ++i) {
            auto* channel = bus->channel(i)->mutableData();
            for (int j = 0; j < length; ++j)
                channel[j] = pcm.samples[static_cast<size_t>(j) * pcm.channels + i];
        }
        if (pcm.sampleRate != 48000)
            bus = lab::AudioBus::createBySampleRateConverting(bus.get(), false, 48000);
        if (!bus) return c.undefined();
        auto channels = c.array();
        for (int i = 0; i < bus->numberOfChannels(); ++i)
            channels.setProperty(static_cast<uint32_t>(i), c.newArrayBuffer(bus->channel(i)->data(), bus->length()*sizeof(float)));
        return channels;
    } catch (const std::exception&) {
        return c.undefined();
    }
}

// SDL consumes queued PCM. Only this worker renders, and JS edits the graph
// between quanta. No JS or LabSound locks on SDL's device callback. The worker
// renders a quantum only when it wins the gate with try_lock, so a busy UI
// thread delays it instead of blocking it; ~21 ms of queued PCM covers that.
struct AudioGraph {
    static constexpr int frames = lab::AudioNode::ProcessingSizeInFrames;
    lab::AudioContext context{true};
    lab::AudioBus block{2, frames};
    std::vector<std::shared_ptr<lab::AudioNode>> nodes;
    std::vector<std::shared_ptr<Worklet>> pending;  // created, not yet opened
    SpinGate mutex;
    std::atomic<double> renderedTime{0};
    SDL_AudioStream* stream = nullptr;
    std::jthread worker;

    std::shared_ptr<Inputs> inputs;
    std::unordered_map<lab::AudioNode*, std::shared_ptr<std::atomic_bool>> ended;
    std::atomic_bool paused{true};
    explicit AudioGraph(std::shared_ptr<Inputs> devices) : inputs(std::move(devices)) {
        pending.reserve(16);
        lab::AudioStreamConfig out{};
        out.desired_channels = 2;
        out.desired_samplerate = 48000;
        auto device = std::make_shared<lab::AudioDevice_Null>(lab::AudioStreamConfig{}, out);
        auto dest = std::make_shared<lab::AudioDestinationNode>(context, device);
        context.setDestinationNode(dest);
        block.setSampleRate(48000);
        nodes.push_back(dest);
    }

    ~AudioGraph() {
        if (worker.joinable()) {
            worker.request_stop();
            paused = false;
            paused.notify_all();
            worker.join();
        }
        for (auto& n : nodes)
            if (auto w = std::dynamic_pointer_cast<Worklet>(n)) w->shutdown();
        if (stream) SDL_DestroyAudioStream(stream);
        // Flush the render-side snapshot of automatic pulls before teardown.
        for (auto& n : nodes) context.removeAutomaticPullNode(n);
        context.destinationNode()->offlineRender(&block, frames);
    }

    void suspend() {
        std::lock_guard lock(mutex);
        paused = true;
        if (stream) SDL_PauseAudioStreamDevice(stream);
    }

    bool resume() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
        if (!stream) stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!stream || !SDL_ResumeAudioStreamDevice(stream)) return false;
        paused = false;
        paused.notify_all();
        if (worker.joinable()) return true;
        worker = std::jthread([this](std::stop_token stop) {
            // Best effort: needs rtkit or RLIMIT_RTPRIO on Linux.
            SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_TIME_CRITICAL);
            float samples[2 * frames];
            std::vector<std::shared_ptr<Worklet>> opening;
            opening.reserve(16);
            while (!stop.stop_requested()) {
                paused.wait(true);
                if (stop.stop_requested()) break;
                // Starting a JS engine allocates, so do it outside the realtime section.
                for (auto& w : opening) w->open();
                opening.clear();
                const int queued = SDL_GetAudioStreamQueued(stream);
                if (queued < 0) break;
                if (queued >= 8 * static_cast<int>(sizeof(samples))) {
                    SDL_Delay(1);
                    continue;
                }
                bool rendered = false;
                {
                    ScopedRealtimeCheck realtime;
                    if (mutex.try_lock()) {
                        std::lock_guard lock(mutex, std::adopt_lock);
                        if (!pending.empty()) opening.swap(pending);
                        else if (!paused) {
                            context.destinationNode()->offlineRender(&block, frames);
                            context.dispatchEvents();
                            for (int i = 0; i < frames; ++i) {
                                samples[i * 2] = block.channel(0)->data()[i];
                                samples[i * 2 + 1] = block.channel(1)->data()[i];
                            }
                            renderedTime.store(context.currentTime(), std::memory_order_relaxed);
                            rendered = true;
                        }
                    }
                }
                if (!rendered) {
                    // Sleep rather than yield: at realtime priority a yield would not let a
                    // lower-priority UI thread that holds the gate run on this core.
                    if (opening.empty()) std::this_thread::sleep_for(std::chrono::microseconds(100));
                    continue;
                }
                if (!SDL_PutAudioStreamData(stream, samples, sizeof(samples))) break;
            }
            std::lock_guard lock(mutex);
            for (auto& n : nodes)
                if (auto w = std::dynamic_pointer_cast<Worklet>(n)) w->shutdown();
        });
        return true;
    }

    std::shared_ptr<lab::AudioNode> node(double id) {
        if (id >= 0 && id < nodes.size() && id == std::floor(id))
            return nodes[static_cast<size_t>(id)];
        return {};
    }

    // JS passes (operation, node id, property, value or destination, time, constant).
    Value call(jsengine::Context& c, Args args) {
        if (args.size() < 6) return c.undefined();
        const auto op = args[0].toString();
        const double id = args[1].toNumber();
        const auto key = args[2].toString();
        const auto value = static_cast<float>(args[3].toNumber());
        const double time = args[4].toNumber();  // float seconds are frames out within the hour
        const auto extra = static_cast<float>(args[5].toNumber());
        if (!std::isfinite(value) || !std::isfinite(time) || !std::isfinite(extra) || time < 0)
            return c.undefined();
        if (op == "resume") {
            if (!resume()) return c.string(SDL_GetError());
            return c.number(1);
        }
        if (op == "suspend") {
            suspend();
            return c.number(1);
        }
        if (op == "time") return c.number(renderedTime.load(std::memory_order_relaxed));
        // Only this (UI) thread changes `nodes`, so it can read it without the
        // gate; worklet mailboxes have their own lock.
        if (op == "post" || op == "poll") {
            auto w = std::dynamic_pointer_cast<Worklet>(node(id));
            if (!w) return c.undefined();
            if (op == "poll") return w->drain(c);
            if (!w->post(key)) return c.undefined();
            return c.number(1);
        }
        std::lock_guard lock(mutex);
        auto n = node(id);
        if (!n) return c.undefined();
        if (op == "worklet") {
            if (value != 1 && value != 2) return c.undefined();
            auto w = std::make_shared<Worklet>(context, static_cast<int>(value), key);
            nodes.push_back(w);
            pending.push_back(std::move(w));
            return c.number(static_cast<double>(nodes.size() - 1));
        }
        if (op == "mic") {
            if (value < 1 || value >= 1e9) return c.undefined();
            auto it = inputs->find(static_cast<int>(value));
            if (it == inputs->end()) return c.undefined();
            auto source = std::make_shared<lab::FunctionNode>(context, 1);
            source->setFunction([mic = it->second](auto&, auto*, int, float* buffer, int count) {
                mic->read(buffer, count);
            });
            source->start(0);
            nodes.push_back(source);
            return c.number(static_cast<double>(nodes.size() - 1));
        }
        if (op == "ended") {
            auto it = ended.find(n.get());
            return c.boolean(it != ended.end() && it->second->load());
        }
        if (op == "create") {
            if (key == "oscillator") nodes.push_back(std::make_shared<lab::OscillatorNode>(context));
            else if (key == "gain") nodes.push_back(std::make_shared<lab::GainNode>(context));
            else if (key == "compressor") nodes.push_back(std::make_shared<lab::DynamicsCompressorNode>(context));
            else if (key == "panner") nodes.push_back(std::make_shared<lab::StereoPannerNode>(context));
            else if (key == "filter") nodes.push_back(std::make_shared<lab::BiquadFilterNode>(context));
            else if (key == "buffer") nodes.push_back(std::make_shared<lab::SampledAudioNode>(context));
            else if (key == "analyser") {
                auto a = std::make_shared<lab::AnalyserNode>(context, 2048);
                context.addAutomaticPullNode(a);
                nodes.push_back(a);
            } else return c.undefined();
            return c.number(static_cast<double>(nodes.size() - 1));
        }
        if (op == "connect" || op == "disconnect") {
            auto dest = node(value);
            if (!dest || dest == n || !n->numberOfOutputs()) return c.undefined();
            if (!key.empty()) {
                auto p = dest->param(key.c_str());
                if (!p) return c.undefined();
                if (op == "connect") context.connectParam(p, n, 0);
                else context.disconnectParam(p, n, 0);
            } else {
                if (!dest->numberOfInputs()) return c.undefined();
                if (op == "connect") context.connect(dest, n);
                else context.disconnect(dest, n);
            }
        } else if (op == "type") {
            if (auto osc = std::dynamic_pointer_cast<lab::OscillatorNode>(n)) {
                if (value != 1 && value != 3 && value != 4 && value != 6) return c.undefined();
                osc->setType(static_cast<lab::OscillatorType>(static_cast<int>(value)));
            } else if (auto filter = std::dynamic_pointer_cast<lab::BiquadFilterNode>(n)) {
                if (value < 1 || value > 8) return c.undefined();
                filter->setType(static_cast<lab::FilterType>(static_cast<int>(value)));
            } else return c.undefined();
        } else if (op == "start" || op == "stop") {
            if (time > 1e9) return c.undefined();
            if (auto osc = std::dynamic_pointer_cast<lab::OscillatorNode>(n)) {
                if (op == "start") osc->start(time);
                else osc->stop(time);
            } else if (auto source = std::dynamic_pointer_cast<lab::SampledAudioNode>(n)) {
                if (op == "stop") source->stop(time);
                else {
                    if (args.size() < 7 || args.size() > 8 || value < 0 || extra <= 0) return c.undefined();
                    std::shared_ptr<lab::AudioBus> bus;
                    for (size_t i = 6; i < args.size(); ++i) {
                        size_t size = 0;
                        auto* data = args[i].getArrayBufferData(&size);
                        if (!data || !size || size % sizeof(float)) return c.undefined();
                        if (size / sizeof(float) > INT_MAX) return c.undefined();
                        if (!bus) bus = std::make_shared<lab::AudioBus>(
                            static_cast<int>(args.size() - 6), static_cast<int>(size / sizeof(float)));
                        if (size != bus->length() * sizeof(float)) return c.undefined();
                        std::memcpy(bus->channel(static_cast<int>(i - 6))->mutableData(), data, size);
                    }
                    bus->setSampleRate(extra);
                    auto flag = std::make_shared<std::atomic_bool>(false);
                    ended[n.get()] = flag;
                    source->setOnEnded([flag]() { *flag = true; });
                    source->setBus(bus);
                    source->start(time, value, key == "loop" ? -1 : 0);
                }
            } else return c.undefined();
        } else if (op == "analyse") {
            auto a = std::dynamic_pointer_cast<lab::AnalyserNode>(n);
            if (!a) return c.undefined();
            if (key == "fftSize") {
                if (value < 32 || value > 2048) return c.undefined();
                int size = static_cast<int>(value);
                if (size & (size - 1)) return c.undefined();
                lab::ContextRenderLock render(&context, "fftSize");
                a->setFftSize(render, size);
            } else if (key == "smoothingTimeConstant") a->setSmoothingTimeConstant(value);
            else if (key == "minDecibels") a->setMinDecibels(value);
            else if (key == "maxDecibels") a->setMaxDecibels(value);
            else if (key == "floatTime" || key == "floatFreq") {
                std::vector<float> data(key == "floatTime" ? a->fftSize() : a->fftSize()/2);
                if (key == "floatTime") a->getFloatTimeDomainData(data);
                else a->getFloatFrequencyData(data);
                return c.newArrayBuffer(data.data(), data.size() * sizeof(float));
            } else {
                std::vector<uint8_t> data(key == "byteTime" ? a->fftSize() : a->fftSize()/2);
                if (key == "byteTime") a->getByteTimeDomainData(data);
                else a->getByteFrequencyData(data);
                return c.newArrayBuffer(data.data(), data.size());
            }
        } else {
            auto p = n->param(key.c_str());
            if (!p) return c.undefined();
            if (op == "read") return c.number(p->value());
            const auto paramTime = static_cast<float>(time);  // LabSound's timelines use floats
            if (op == "write") p->setValue(value);
            else if (op == "set") p->setValueAtTime(value, paramTime);
            else if (op == "linear") p->linearRampToValueAtTime(value, paramTime);
            else if (op == "exponential" && value > 0) p->exponentialRampToValueAtTime(value, paramTime);
            else if (op == "target" && extra > 0) p->setTargetAtTime(value, paramTime, extra);
            else if (op == "cancel") p->cancelScheduledValues(paramTime);
            else return c.undefined();
        }
        return c.number(1);
    }
};
} // namespace

void registerWebAudioBindings(jsengine::Context& ctx) {
    // Inspect registrations in a throwaway realm. Evaluating a module in the
    // sketch would give it the UI's globals and run its side effects there.
    ctx.setGlobal("_inspectWorklet", ctx.function("_inspectWorklet", [](jsengine::Context& c, Value, Args args) {
        if (args.empty()) return c.undefined();
        auto engine = jsengine::createEngine();
        auto probe = engine->createContext();
        auto result = probe->eval(args[0].toString(), "worklet-registration.js");
        if (probe->hasException()) return c.string(probe->getExceptionMessage());
        return c.string(result.toString());
    }));
    auto inputs = std::make_shared<Inputs>();
    ctx.setGlobal("_decodeAudio", ctx.function("_decodeAudio", [](jsengine::Context& c, Value, Args args) {
        return decode(c, args);
    }));
    ctx.setGlobal("_audioInput", ctx.function("_audioInput", [inputs, next = 1]
                  (jsengine::Context& c, Value, Args args) mutable {
        if (args.empty()) {
            int count = 0;
            auto* devices = SDL_GetAudioRecordingDevices(&count);
            auto result = c.array();
            for (int i = 0; i < count; ++i) {
                auto device = c.object();
                device.setProperty("kind", c.string("audioinput"));
                device.setProperty("deviceId", c.string(std::to_string(devices[i])));
                const auto* label = SDL_GetAudioDeviceName(devices[i]);
                device.setProperty("label", c.string(label ? label : "Microphone"));
                result.setProperty(static_cast<uint32_t>(i), std::move(device));
            }
            SDL_free(devices);
            return result;
        }
        const double id = args[0].toNumber();
        if (!(id >= 0 && id <= UINT32_MAX)) return c.undefined();
        if (args.size() > 1) {
            if (id > INT_MAX) return c.undefined();
            auto it = inputs->find(static_cast<int>(id));
            if (it != inputs->end()) {
                it->second->stop();
                inputs->erase(it);
            }
            return c.undefined();
        }
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 48000};
        auto mic = std::make_shared<Microphone>();
        auto device = id ? static_cast<SDL_AudioDeviceID>(id) : SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
        if (id) {
            int count = 0;
            auto* devices = SDL_GetAudioRecordingDevices(&count);
            bool found = false;
            for (int i = 0; i < count; ++i) found |= devices[i] == device;
            SDL_free(devices);
            if (!found) return c.string("Invalid audio input device");
        }
        mic->stream = SDL_OpenAudioDeviceStream(device, &spec, Microphone::onCapture, nullptr);
        if (!mic->stream || !SDL_ResumeAudioStreamDevice(mic->stream)) return c.string(SDL_GetError());
        inputs->emplace(next, std::move(mic));
        return c.number(next++);
    }));
    ctx.setGlobal("_createAudioGraph", ctx.function("_createAudioGraph", [inputs](jsengine::Context& c, Value, Args) {
        log_set_level(LOGLEVEL_WARN);
        return c.function("audioGraph", [graph = std::make_shared<AudioGraph>(inputs)]
                          (jsengine::Context& js, Value, Args args) mutable {
            if (!graph || args.empty()) return js.undefined();
            if (args[0].toString() == "close") {
                graph.reset();
                return js.number(1);
            }
            auto active = graph;
            return active->call(js, args);
        });
    }));
    ctx.eval(R"JS(
(() => {
const createGraph = globalThis._createAudioGraph;
delete globalThis._createAudioGraph;

class AudioParam {
    constructor(node, name) {
        this._node = node;
        this._name = name;
        this.defaultValue = this.value;
    }
    _apply(op, value, time, constant) {
        this._node._call(op, this._name, value, time, constant);
        return this;
    }
    get value() { return this._node._call('read', this._name); }
    set value(v) { this._apply('write', v); }
    setValueAtTime(v,t) { return this._apply('set',v,t); }
    linearRampToValueAtTime(v,t) { return this._apply('linear',v,t); }
    exponentialRampToValueAtTime(v,t) { return this._apply('exponential',v,t); }
    setTargetAtTime(v,t,k) { return this._apply('target',v,t,k); }
    cancelScheduledValues(t) { return this._apply('cancel',0,t); }
}

class AudioNode {
    constructor(context, kind, params = []) {
        this.context = context;
        this._id = kind ? context._call('create',0,kind) : 0;
        this._outputs = new Set();
        this.channelCount = 2;
        this.numberOfInputs = kind === 'oscillator' || kind === 'buffer' ? 0 : 1;
        this.numberOfOutputs = kind ? 1 : 0;
        for (const name of params) this[name] = new AudioParam(this, name);
    }
    _call(op,...args) { return this.context._call(op,this._id,...args); }
    _route(op,dest) {
        const node = dest instanceof AudioParam ? dest._node : dest;
        if (!(node instanceof AudioNode) || node.context !== this.context)
            throw TypeError('Expected a node or parameter in the same AudioContext');
        this._call(op,dest instanceof AudioParam ? dest._name : '',node._id);
    }
    connect(dest, output = 0, input = 0) {
        if (input || output) throw RangeError('Only port 0 is supported');
        if (!this._outputs.has(dest)) {
            this._route('connect',dest);
            this._outputs.add(dest);
        }
        if (!(dest instanceof AudioParam)) return dest;
    }
    disconnect(dest) {
        for (const target of this._outputs) {
            if (dest === undefined || dest === 0 || dest === target) {
                this._route('disconnect',target);
                this._outputs.delete(target);
            }
        }
    }
}

class OscillatorNode extends AudioNode {
    constructor(ctx) {
        super(ctx,'oscillator',['frequency','detune']);
        this.type = 'sine';
    }
    get type() { return this._type; }
    set type(type) {
        this._call('type','',Number(({sine:1,square:3,sawtooth:4,triangle:6})[type]));
        this._type = type;
    }
    start(t = 0) {
        if (this._started) throw Error('Oscillator already started');
        this._call('start','',0,t);
        this._started = true;
    }
    stop(t = 0) { this._call('stop','',0,t); }
}
class GainNode extends AudioNode {
    constructor(ctx) { super(ctx,'gain',['gain']); }
}
class StereoPannerNode extends AudioNode {
    constructor(ctx) { super(ctx,'panner',['pan']); this.pan.value = 0; }
}
class DynamicsCompressorNode extends AudioNode {
    constructor(ctx) { super(ctx,'compressor',['threshold','knee','ratio','attack','release']); }
    get reduction() { return this._call('read','reduction'); }
}
class BiquadFilterNode extends AudioNode {
    constructor(ctx) { super(ctx,'filter',['frequency','Q','gain','detune']); this.type = 'lowpass'; }
    get type() { return this._type; }
    set type(type) {
        const types = ['lowpass','highpass','bandpass','lowshelf','highshelf','peaking','notch','allpass'];
        this._call('type','',types.indexOf(type)+1);
        this._type = type;
    }
}
class AudioBuffer {
    constructor({numberOfChannels = 1,length,sampleRate}) {
        if (![1,2].includes(numberOfChannels) || !(length >= 1) || !(sampleRate > 0))
            throw RangeError('Expected mono or stereo audio');
        this._data = Array.from({length:numberOfChannels}, () => new Float32Array(length));
        this.numberOfChannels = numberOfChannels;
        this.sampleRate = sampleRate;
        this.length = this._data[0].length;
        this.duration = this.length / sampleRate;
    }
    getChannelData(i) { return this._data[i]; }
}
class AudioBufferSourceNode extends AudioNode {
    constructor(ctx) {
        super(ctx,'buffer',['playbackRate','detune']);
        this.buffer = null;
        this._listeners = new Set();
        this.loop = false;
    }
    start(t = 0,offset = 0,duration) {
        if (this._started) throw Error('Source already started');
        if (this.buffer) {
            this._call('start',this.loop ? 'loop' : '',offset,t,this.buffer.sampleRate,
                       ...this.buffer._data.map(a => a.buffer));
            this.context._watch(this);
            if (duration !== undefined) this.stop(Math.max(t,this.context.currentTime)+duration);
        }
        this._started = true;
    }
    addEventListener(type,fn) { if (type === 'ended') this._listeners.add(fn); }
    removeEventListener(type,fn) { if (type === 'ended') this._listeners.delete(fn); }
    _poll() {
        if (!this._call('ended')) return;
        this.context._ports.delete(this);
        const event = {type:'ended',target:this};
        this.onended?.(event);
        for (const fn of this._listeners) fn(event);
    }
    stop(t = 0) { this._call('stop','',0,t); }
}
class AnalyserNode extends AudioNode {
    constructor(ctx) {
        super(ctx,'analyser');
        for (const [key,initial] of Object.entries({fftSize:2048,minDecibels:-100,maxDecibels:-30,smoothingTimeConstant:0.8})) {
            let value = initial;
            Object.defineProperty(this,key,{
                get: () => value,
                set: v => { this._call('analyse',key,v); value = v; }
            });
        }
    }
    get frequencyBinCount() { return this.fftSize/2; }
    _copy(out,key,Type,count) {
        const data = new Type(this._call('analyse',key));
        out.set(data.subarray(0,Math.min(out.length,count)));
    }
    getByteFrequencyData(a) { this._copy(a,'byteFreq',Uint8Array,this.frequencyBinCount); }
    getFloatFrequencyData(a) { this._copy(a,'floatFreq',Float32Array,this.frequencyBinCount); }
    getByteTimeDomainData(a) { this._copy(a,'byteTime',Uint8Array,this.fftSize); }
    getFloatTimeDomainData(a) { this._copy(a,'floatTime',Float32Array,this.fftSize); }
}

)JS" R"JS(

// Worklet modules use a separate JS realm on the audio worker. Pass source
// and plain options across the boundary, never functions from the UI engine.
const workletPrelude = `
globalThis.sampleRate = 48000;
globalThis.currentTime = 0;
globalThis.currentFrame = 0;
const processors = new Map();
function registerProcessor(name, ctor) {
    if (processors.has(name)) throw Error('Duplicate audio processor ' + name);
    if (typeof ctor.prototype.process !== 'function') throw TypeError('Expected process()');
    processors.set(name, ctor);
}
function AudioWorkletProcessor() {
    this.port = {
        postMessage(data) {
            const buffers = [];
            const json = JSON.stringify(data, (_,v) => {
                if (v instanceof ArrayBuffer) return {__pcm:buffers.push(v)-1};
                if (ArrayBuffer.isView(v)) return Array.from(v);
                return v;
            });
            _send(json, ...buffers);
        }
    };
}
function setupProcessor(name, options) {
    const Ctor = processors.get(name);
    const processor = new Ctor(options);
    const params = {};
    for (const desc of Ctor.parameterDescriptors || [])
        params[desc.name] = new Float32Array([options.parameterData?.[desc.name] ?? desc.defaultValue ?? 0]);
    // p5's recorder and amplitude processors request stereo even for a mono source.
    const stereo = options.processorOptions?.numInputChannels === 2;
    let ctl, inPool, outPool, inputList, outputList, length = -1, connected = -1, duplicate = false;
    // The host reads and writes PCM and control values in _io directly, so a
    // quantum allocates nothing here unless the channel layout changes.
    globalThis._bind = (channels, frames, maxInputs) => {
        const io = new ArrayBuffer(64 + (maxInputs + 1 + channels) * frames * 4);
        const view = i => new Float32Array(io, 64 + i * frames * 4, frames);
        ctl = new Float64Array(io, 0, 8);
        inPool = Array.from({length:maxInputs + 1}, (_, i) => view(i));
        outPool = Array.from({length:channels}, (_, i) => view(maxInputs + 1 + i));
        globalThis._io = io;
    };
    function layout(count, inputs) {
        length = count;
        connected = inputs;
        outputList = [outPool.map(a => a.subarray(0, count))];
        duplicate = inputs === 1 && stereo && options.numberOfInputs !== 0;
        const channels = inPool.slice(0, inputs).map(a => a.subarray(0, count));
        if (duplicate) channels.push(inPool[inPool.length - 1].subarray(0, count));
        inputList = options.numberOfInputs === 0 ? [] : [channels];
    }
    globalThis._deliver = messages => {
        for (let i = 0; i < messages.length; i++) {
            const event = JSON.parse(messages[i]);
            if (event.param !== undefined) params[event.param][0] = event.value;
            else processor.port.onmessage?.(event);
        }
    };
    globalThis._render = () => {
        globalThis.currentTime = ctl[0];
        globalThis.currentFrame = Math.round(ctl[0] * sampleRate);
        if (ctl[3] !== length || ctl[1] !== connected) layout(ctl[3], ctl[1]);
        const output = outputList[0];
        for (let i = 0; i < output.length; i++) output[i].fill(0);
        if (duplicate) inputList[0][1].set(inputList[0][0]);
        ctl[2] = processor.process(inputList, outputList, params) ? 1 : 0;
    };
}
`;
class AudioWorklet {
    constructor() { this._modules = new Map(); }
    async addModule(url) {
        const response = await fetch(url);
        if (!response.ok) throw Error('Cannot load worklet ' + url);
        const source = await response.text();
        const code = workletPrelude + '\n{\n' + source + '\n}\n';
        const metadata = _inspectWorklet(code +
            'JSON.stringify([...processors].map(([name,Ctor]) => [name,Ctor.parameterDescriptors || []]))');
        if (!metadata.startsWith('[')) throw Error(metadata);
        for (const [name,params] of JSON.parse(metadata)) {
            if (this._modules.has(name)) throw Error('Duplicate audio processor ' + name);
            this._modules.set(name,{code,params});
        }
    }
}
class AudioWorkletNode extends AudioNode {
    constructor(ctx,name,options = {}) {
        const module = ctx.audioWorklet._modules.get(name);
        if (!module) throw Error('Unregistered audio processor ' + name);
        if ((options.numberOfInputs ?? 1) > 1 || (options.numberOfOutputs ?? 1) !== 1)
            throw RangeError('Expected at most one input and one output');
        super(ctx);
        const code = module.code + 'setupProcessor(' +
                     JSON.stringify(name) + ',' + JSON.stringify(options) + ');';
        this._id = ctx._call('worklet',0,code,options.outputChannelCount?.[0] ?? 2);
        this.numberOfInputs = options.numberOfInputs ?? 1;
        this.numberOfOutputs = 1;
        this.parameters = new Map();
        for (const desc of module.params) {
            let value = options.parameterData?.[desc.name] ?? desc.defaultValue ?? 0;
            const node = this;
            this.parameters.set(desc.name, {
                ...desc,
                get value() { return value; },
                set value(v) {
                    if (!Number.isFinite(v)) throw TypeError('Expected finite parameter');
                    node._call('post',JSON.stringify({param:desc.name,value:v}));
                    value = v;
                }
            });
        }
        this.port = {
            postMessage: data => this._call('post',JSON.stringify({data})),
            close: () => ctx._ports.delete(this)
        };
        ctx._watch(this);
    }
    _poll() {
        const messages = this._call('poll');
        if (messages.error) {
            this.port.close();
            if (this.onprocessorerror) this.onprocessorerror({message:messages.error});
            else console.error('AudioWorklet',messages.error);
        }
        for (const [json,...buffers] of messages) {
            const data = JSON.parse(json,(_,v) => Number.isInteger(v?.__pcm) ? buffers[v.__pcm] : v);
            this.port.onmessage?.({data});
        }
    }
}

class MediaStreamTrack {
    constructor(id) {
        this.kind = 'audio';
        this.readyState = 'live';
        this._id = id;
    }
    stop() {
        if (this.readyState === 'live') _audioInput(this._id,true);
        this.readyState = 'ended';
    }
}
class MediaStream {
    constructor(track) { this._track = track; }
    get active() { return this._track.readyState === 'live'; }
    getTracks() { return [this._track]; }
    getAudioTracks() { return this.getTracks(); }
}
navigator.mediaDevices = {
    ...navigator.mediaDevices,
    async enumerateDevices() { return _audioInput(); },
    async getUserMedia({audio,video} = {}) {
        if (!audio || video) throw Error('Only audio input is available');
        const device = audio.deviceId?.exact ?? audio.deviceId;
        const id = _audioInput(!device || device === 'default' ? 0 : Number(device));
        if (typeof id !== 'number') throw Error(id || 'Invalid audio device');
        return new MediaStream(new MediaStreamTrack(id));
    }
};
class MediaStreamAudioSourceNode extends AudioNode {
    constructor(ctx,{mediaStream}) {
        if (!mediaStream.active) throw Error('Microphone is stopped');
        super(ctx);
        this.mediaStream = mediaStream;
        this.numberOfInputs = 0;
        this.numberOfOutputs = 1;
        this._id = ctx._call('mic',0,'',mediaStream.getAudioTracks()[0]._id);
    }
}

class AudioContext {
    constructor() {
        this._graph = createGraph();
        this.sampleRate = 48000;
        this.state = 'suspended';
        this.destination = new AudioNode(this);
        this.audioWorklet = new AudioWorklet();
        this._ports = new Set();
    }
    _call(op,id = 0,key = '',v = 0,t = 0,k = 0,...buffers) {
        const result = this._graph(op,id,key,+v,+t,+k,...buffers);
        if (typeof result === 'string') throw Error(result);
        if (result === undefined) throw Error('LabSound: invalid ' + op + ' ' + key);
        return result;
    }
    get currentTime() { return this.state === 'closed' ? this._end : this._call('time'); }
    async resume() { this._call('resume'); this.state = 'running'; }
    async suspend() { this._call('suspend'); this.state = 'suspended'; }
    async close() { this._end = this.currentTime; this._call('close'); this.state = 'closed'; this._ports.clear(); }
    _watch(node) {
        this._ports.add(node);
        if (this._timer === undefined) this._timer = setInterval(() => {
            if (this.state === 'closed' || !this._ports.size) {
                clearInterval(this._timer);
                this._timer = undefined;
                return;
            }
            for (const port of this._ports) port._poll();
        }, 10);
    }
    createMediaStreamSource(mediaStream) { return new MediaStreamAudioSourceNode(this,{mediaStream}); }
    decodeAudioData(data,success,failure) {
        const promise = Promise.resolve().then(() => {
            const channels = _decodeAudio(data);
            if (!channels?.length) throw Error('Invalid or unsupported audio data');
            const buffer = this.createBuffer(channels.length,channels[0].byteLength/4,this.sampleRate);
            channels.forEach((bytes,i) => buffer.getChannelData(i).set(new Float32Array(bytes)));
            return buffer;
        });
        if (success || failure) promise.then(success,failure);
        return promise;
    }
    createGain() { return new GainNode(this); }
    createOscillator() { return new OscillatorNode(this); }
    createStereoPanner() { return new StereoPannerNode(this); }
    createDynamicsCompressor() { return new DynamicsCompressorNode(this); }
    createBiquadFilter() { return new BiquadFilterNode(this); }
    createAnalyser() { return new AnalyserNode(this); }
    createBufferSource() { return new AudioBufferSourceNode(this); }
    createBuffer(numberOfChannels,length,sampleRate) { return new AudioBuffer({numberOfChannels,length,sampleRate}); }
}
const api = {MediaStream,MediaStreamTrack,MediaStreamAudioSourceNode,AudioWorkletNode,AudioContext,AudioNode,AudioParam,AudioBuffer,AudioBufferSourceNode,OscillatorNode,
             GainNode,StereoPannerNode,DynamicsCompressorNode,BiquadFilterNode,AnalyserNode};
Object.assign(globalThis,api);
Object.assign(window,api);
})();
)JS", "web-audio");
}
} // namespace mgfx
