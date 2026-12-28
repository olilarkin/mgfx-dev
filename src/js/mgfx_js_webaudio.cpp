#include "mgfx_audio_decode.h"
#include "mgfx_js_webaudio_api.h"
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
#include <LabSound/resonance/ResonanceAudioNode.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <algorithm>
#include <array>
#include <unordered_map>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string_view>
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

    // Sets a property of a ResonanceAudio scene, or of one of its sources.
    static Value setScene(jsengine::Context& c, lab::ResonanceAudioNode& scene, const std::string& key,
                          int source, Args args) {
        using Scene = lab::ResonanceAudioNode;
        std::array<float, 16> v{};
        if (args.size() > v.size()) return c.undefined();
        for (size_t i = 0; i < args.size(); ++i) {
            v[i] = static_cast<float>(args[i].toNumber());
            if (!std::isfinite(v[i])) return c.undefined();
        }
        const auto point = [&v](size_t i) { return lab::FloatPoint3D{v[i], v[i + 1], v[i + 2]}; };
        const auto has = [&](std::string_view name, size_t count) { return key == name && args.size() == count; };
        try {
            if (has("create", 0)) return c.number(scene.createSource());
            if (has("destroy", 0)) scene.destroySource(source);
            else if (has("listenerPosition", 3)) scene.setListenerPosition(point(0));
            else if (has("listenerOrientation", 6)) scene.setListenerOrientation(point(0), point(3));
            else if (has("room", 16)) {
                Scene::Room room;
                room.position = point(0);
                room.dimensions = point(3);
                Scene::Material* walls[] = {&room.left, &room.right, &room.down, &room.up, &room.front, &room.back};
                for (size_t i = 0; i < 6; ++i) {
                    if (v[6 + i] < 0 || v[6 + i] > static_cast<float>(Scene::Material::Uniform)) return c.undefined();
                    *walls[i] = static_cast<Scene::Material>(static_cast<int>(v[6 + i]));
                }
                room.reflectionGain = v[12];
                room.reverbGain = v[13];
                room.reverbTime = v[14];
                room.reverbBrightness = v[15];
                scene.setRoom(room);
            }
            else if (has("position", 3)) scene.setSourcePosition(source, point(0));
            else if (has("orientation", 6)) scene.setSourceOrientation(source, point(0), point(3));
            else if (has("gain", 1)) scene.setSourceGain(source, v[0]);
            else if (has("distance", 3) && v[0] >= 0 && v[0] <= 2)
                scene.setSourceDistanceModel(source, static_cast<Scene::Rolloff>(static_cast<int>(v[0])), v[1], v[2]);
            else if (has("directivity", 2)) scene.setSourceDirectivity(source, v[0], v[1]);
            else if (has("width", 1)) scene.setSourceWidth(source, v[0]);
            else if (has("occlusion", 1)) scene.setSourceOcclusion(source, v[0]);
            else if (has("nearField", 1)) scene.setSourceNearFieldGain(source, v[0]);
            else if (has("roomGain", 1)) scene.setSourceRoomGain(source, v[0]);
            else return c.undefined();
        } catch (const std::exception& e) {
            return c.string(e.what());
        }
        return c.number(1);
    }

    // JS passes (operation, node id, property, value or destination, time, constant).
    // constant is the input to connect to for "connect" and "disconnect".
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
        // Building the renderer takes a while, so do it before taking the gate.
        if (op == "resonance") {
            if (value < 1 || value > 256 || value != std::floor(value)) return c.undefined();
            const auto quality = extra == 1 ? lab::ResonanceAudioNode::Quality::Low
                : extra == 2 ? lab::ResonanceAudioNode::Quality::Medium
                             : lab::ResonanceAudioNode::Quality::High;
            try {
                auto scene = std::make_shared<lab::ResonanceAudioNode>(context, static_cast<int>(value), quality);
                std::lock_guard lock(mutex);
                nodes.push_back(std::move(scene));
            } catch (const std::exception& e) {
                return c.string(e.what());
            }
            return c.number(static_cast<double>(nodes.size() - 1));
        }
        // The scene has a lock of its own, which the worker only tries to take.
        if (op == "scene") {
            auto scene = std::dynamic_pointer_cast<lab::ResonanceAudioNode>(node(id));
            if (!scene) return c.undefined();
            return setScene(c, *scene, key, static_cast<int>(value), args.subspan(6));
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
                if (extra < 0 || extra >= dest->numberOfInputs()) return c.undefined();
                const int input = static_cast<int>(extra);
                if (op == "connect") context.connect(dest, n, input);
                else context.disconnect(dest, n, input);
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
    ctx.eval(webAudioApi, "web-audio");
}
} // namespace mgfx
