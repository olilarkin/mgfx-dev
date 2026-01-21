#include "mgfx_cmajor.h"

// Must define before including Cmajor headers
#undef CHOC_ASSERT
#define CHOC_ASSERT(x) assert(x)
#define CMAJOR_DLL 1

#include <cmajor/API/cmaj_Engine.h>
#include <cmajor/helpers/cmaj_Patch.h>
#include <cmajor/helpers/cmaj_PatchWorker_QuickJS.h>

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>

#include <atomic>
#include <cassert>
#include <mutex>
#include <vector>

namespace mgfx {

struct CmajorEngine::Impl {
    Config config;
    std::string lastError;

    // SDL audio
    SDL_AudioDeviceID deviceId = 0;
    SDL_AudioStream* stream = nullptr;
    SDL_AudioSpec deviceSpec = {};
    std::atomic<bool> running{false};
    std::atomic<float> volume{1.0f};

    // Cmajor patch
    std::unique_ptr<cmaj::Patch> patch;
    bool libraryLoaded = false;

    // Audio buffers (channel-major, not interleaved)
    choc::buffer::ChannelArrayBuffer<float> inputBuffer;
    choc::buffer::ChannelArrayBuffer<float> outputBuffer;

    // Interleaved output buffer for SDL
    std::vector<float> interleavedOutput;

    // MIDI message queue (simple lock for now, could use lock-free FIFO)
    std::mutex midiMutex;
    std::vector<std::pair<std::array<uint8_t, 3>, uint32_t>> pendingMidi;

    // Block dispatcher for processing
    choc::audio::AudioMIDIBlockDispatcher blockDispatcher;

    // Callback
    AudioCallback audioCallback;

    // Stats
    std::atomic<uint64_t> samplesPlayed{0};
    std::atomic<uint64_t> underruns{0};

    Impl (const Config& cfg) : config (cfg) {
        // Initialize SDL audio subsystem if needed
        if (! SDL_WasInit (SDL_INIT_AUDIO)) {
            if (! SDL_InitSubSystem (SDL_INIT_AUDIO)) {
                lastError = std::string ("Failed to initialize SDL audio: ") + SDL_GetError();
                return;
            }
        }

        // Load Cmajor library
        if (! cmaj::Library::initialise (config.libraryPath)) {
            lastError = "Failed to load Cmajor library from: " + config.libraryPath;
            return;
        }
        libraryLoaded = true;

        // Create patch
        patch = std::make_unique<cmaj::Patch>();
        patch->createEngine = [&] { return cmaj::Engine::create(); };
        enableQuickJSPatchWorker (*patch);

        // Set playback params
        patch->setPlaybackParams ({
            static_cast<double> (config.sampleRate),
            static_cast<uint32_t> (config.blockSize),
            static_cast<choc::buffer::ChannelCount> (config.inputChannels),
            static_cast<choc::buffer::ChannelCount> (config.outputChannels)
        });

        // Allocate channel-major buffers
        uint32_t inCh = config.inputChannels > 0 ? static_cast<uint32_t> (config.inputChannels) : 1;
        uint32_t outCh = static_cast<uint32_t> (config.outputChannels);
        uint32_t blockSize = static_cast<uint32_t> (config.blockSize);

        inputBuffer.resize ({inCh, blockSize});
        outputBuffer.resize ({outCh, blockSize});
        inputBuffer.clear();
        outputBuffer.clear();

        // Interleaved buffer for SDL output
        interleavedOutput.resize (static_cast<size_t> (config.blockSize * config.outputChannels));

        // Initialize block dispatcher
        blockDispatcher.reset (static_cast<double> (config.sampleRate));

        // Open audio device
        deviceSpec.freq = config.sampleRate;
        deviceSpec.format = SDL_AUDIO_F32;
        deviceSpec.channels = config.outputChannels;

        deviceId = SDL_OpenAudioDevice (SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &deviceSpec);
        if (! deviceId) {
            lastError = std::string ("Failed to open audio device: ") + SDL_GetError();
            return;
        }

        // Create audio stream
        stream = SDL_CreateAudioStream (&deviceSpec, &deviceSpec);
        if (! stream) {
            lastError = std::string ("Failed to create audio stream: ") + SDL_GetError();
            SDL_CloseAudioDevice (deviceId);
            deviceId = 0;
            return;
        }

        // Bind stream to device
        if (! SDL_BindAudioStream (deviceId, stream)) {
            lastError = std::string ("Failed to bind audio stream: ") + SDL_GetError();
            SDL_DestroyAudioStream (stream);
            SDL_CloseAudioDevice (deviceId);
            stream = nullptr;
            deviceId = 0;
            return;
        }

        // Set callback
        if (! SDL_SetAudioStreamGetCallback (stream, audioCallbackStatic, this)) {
            lastError = std::string ("Failed to set audio callback: ") + SDL_GetError();
            SDL_DestroyAudioStream (stream);
            SDL_CloseAudioDevice (deviceId);
            stream = nullptr;
            deviceId = 0;
            return;
        }

        SDL_Log ("CmajorEngine: Initialized (freq=%d, channels=%d, blockSize=%d)",
                 deviceSpec.freq, deviceSpec.channels, config.blockSize);
    }

    ~Impl() {
        running = false;
        if (stream) SDL_DestroyAudioStream (stream);
        if (deviceId) SDL_CloseAudioDevice (deviceId);
        patch.reset();
        if (libraryLoaded) cmaj::Library::shutdown();
    }

    bool isValid() const {
        return libraryLoaded && deviceId != 0 && stream != nullptr;
    }

    static void SDLCALL audioCallbackStatic (void* userdata, SDL_AudioStream* /*stream*/,
                                             int additionalAmount, int /*totalAmount*/) {
        auto* self = static_cast<Impl*> (userdata);
        self->fillAudioBuffer (additionalAmount);
    }

    void fillAudioBuffer (int additionalAmount) {
        if (! running.load() || ! patch || ! patch->isPlayable()) {
            // Output silence
            std::vector<float> silence (static_cast<size_t> (additionalAmount / sizeof (float)), 0.0f);
            SDL_PutAudioStreamData (stream, silence.data(), additionalAmount);
            return;
        }

        int bytesPerFrame = static_cast<int> (sizeof (float)) * config.outputChannels;
        int framesNeeded = additionalAmount / bytesPerFrame;
        float vol = volume.load();

        // Process in chunks of blockSize
        int framesProcessed = 0;
        while (framesProcessed < framesNeeded) {
            uint32_t framesToProcess = static_cast<uint32_t> (
                std::min (config.blockSize, framesNeeded - framesProcessed));

            // Clear input buffer (for synths with no input)
            inputBuffer.clear();

            // Resize output buffer to match frames needed
            outputBuffer.resize ({static_cast<uint32_t> (config.outputChannels), framesToProcess});

            // Add pending MIDI messages
            {
                std::lock_guard<std::mutex> lock (midiMutex);
                for (const auto& [data, offset] : pendingMidi) {
                    int length = (data[0] & 0xF0) == 0xC0 || (data[0] & 0xF0) == 0xD0 ? 2 : 3;
                    patch->addMIDIMessage (static_cast<int> (offset), data.data(), static_cast<uint32_t> (length));
                }
                pendingMidi.clear();
            }

            // Set up block dispatcher with our buffers
            auto inputView = inputBuffer.getSection (
                choc::buffer::ChannelRange {0, inputBuffer.getNumChannels()},
                choc::buffer::FrameRange {0, framesToProcess});
            auto outputView = outputBuffer.getSection (
                choc::buffer::ChannelRange {0, outputBuffer.getNumChannels()},
                choc::buffer::FrameRange {0, framesToProcess});
            blockDispatcher.setAudioBuffers (inputView, outputView);

            // Process using the block dispatcher
            blockDispatcher.processInChunks ([this] (const choc::audio::AudioMIDIBlockDispatcher::Block& block) {
                patch->process (block, true);
            });

            // Convert channel-major output to interleaved for SDL
            for (uint32_t frame = 0; frame < framesToProcess; ++frame) {
                for (int ch = 0; ch < config.outputChannels; ++ch) {
                    size_t idx = frame * static_cast<uint32_t> (config.outputChannels) + static_cast<uint32_t> (ch);
                    interleavedOutput[idx] = outputBuffer.getSample (static_cast<uint32_t> (ch), frame) * vol;
                }
            }

            // Put data into stream
            int bytesToWrite = static_cast<int> (framesToProcess) * bytesPerFrame;
            SDL_PutAudioStreamData (stream, interleavedOutput.data(), bytesToWrite);

            // Call user callback with interleaved data
            if (audioCallback) {
                audioCallback (interleavedOutput.data(), static_cast<size_t> (framesToProcess), config.outputChannels);
            }

            framesProcessed += static_cast<int> (framesToProcess);
            samplesPlayed.fetch_add (static_cast<uint64_t> (framesToProcess), std::memory_order_relaxed);
        }
    }

    void sendMIDI (const uint8_t* data, uint32_t length, uint32_t frameOffset) {
        if (length == 0 || length > 3) return;
        std::array<uint8_t, 3> msg = {0, 0, 0};
        for (uint32_t i = 0; i < length; ++i) {
            msg[i] = data[i];
        }
        std::lock_guard<std::mutex> lock (midiMutex);
        pendingMidi.emplace_back (msg, frameOffset);
    }
};

// Public API implementation

CmajorEngine::CmajorEngine (const Config& config)
    : impl_ (std::make_unique<Impl> (config)) {}

CmajorEngine::~CmajorEngine() = default;

bool CmajorEngine::isValid() const { return impl_->isValid(); }
std::string CmajorEngine::lastError() const { return impl_->lastError; }

bool CmajorEngine::loadPatch (const std::string& patchPath, bool synchronous) {
    if (! impl_->patch) return false;

    try {
        cmaj::PatchManifest manifest;
        manifest.initialiseWithFile (patchPath);

        if (! impl_->patch->preload (manifest)) {
            impl_->lastError = "Failed to preload patch";
            return false;
        }

        cmaj::Patch::LoadParams params;
        params.manifest = manifest;

        if (! impl_->patch->loadPatch (params, synchronous)) {
            impl_->lastError = "Failed to load patch";
            return false;
        }

        return true;
    }
    catch (const std::exception& e) {
        impl_->lastError = std::string ("Exception loading patch: ") + e.what();
        return false;
    }
}

void CmajorEngine::unload() {
    if (impl_->patch) impl_->patch->unload();
}

bool CmajorEngine::isLoaded() const {
    return impl_->patch && impl_->patch->isLoaded();
}

bool CmajorEngine::isPlayable() const {
    return impl_->patch && impl_->patch->isPlayable();
}

std::string CmajorEngine::patchName() const {
    return impl_->patch ? impl_->patch->getName() : "";
}

std::string CmajorEngine::patchDescription() const {
    return impl_->patch ? impl_->patch->getDescription() : "";
}

void CmajorEngine::setAutoRebuild (bool enable) {
    if (impl_->patch) impl_->patch->setAutoRebuildOnFileChange (enable);
}

void CmajorEngine::start() {
    impl_->running = true;
}

void CmajorEngine::stop() {
    impl_->running = false;
}

bool CmajorEngine::isRunning() const {
    return impl_->running.load();
}

void CmajorEngine::setVolume (float vol) {
    impl_->volume = std::clamp (vol, 0.0f, 1.0f);
}

float CmajorEngine::volume() const {
    return impl_->volume.load();
}

int CmajorEngine::sampleRate() const {
    return impl_->config.sampleRate;
}

int CmajorEngine::outputChannels() const {
    return impl_->config.outputChannels;
}

void CmajorEngine::sendMIDI (const uint8_t* data, uint32_t length, uint32_t frameOffset) {
    impl_->sendMIDI (data, length, frameOffset);
}

void CmajorEngine::sendNoteOn (int channel, int note, int velocity) {
    uint8_t msg[3] = {
        static_cast<uint8_t> (0x90 | (channel & 0x0F)),
        static_cast<uint8_t> (note & 0x7F),
        static_cast<uint8_t> (velocity & 0x7F)
    };
    sendMIDI (msg, 3, 0);
}

void CmajorEngine::sendNoteOff (int channel, int note, int velocity) {
    uint8_t msg[3] = {
        static_cast<uint8_t> (0x80 | (channel & 0x0F)),
        static_cast<uint8_t> (note & 0x7F),
        static_cast<uint8_t> (velocity & 0x7F)
    };
    sendMIDI (msg, 3, 0);
}

void CmajorEngine::sendCC (int channel, int controller, int value) {
    uint8_t msg[3] = {
        static_cast<uint8_t> (0xB0 | (channel & 0x0F)),
        static_cast<uint8_t> (controller & 0x7F),
        static_cast<uint8_t> (value & 0x7F)
    };
    sendMIDI (msg, 3, 0);
}

void CmajorEngine::sendPitchBend (int channel, int value) {
    uint8_t msg[3] = {
        static_cast<uint8_t> (0xE0 | (channel & 0x0F)),
        static_cast<uint8_t> (value & 0x7F),
        static_cast<uint8_t> ((value >> 7) & 0x7F)
    };
    sendMIDI (msg, 3, 0);
}

void CmajorEngine::setParameter (std::string_view endpointID, float value, uint32_t framesToReach) {
    if (! impl_->patch) return;
    impl_->patch->sendEventOrValueToPatch (
        cmaj::EndpointID::create (std::string (endpointID)),
        choc::value::createFloat32 (value),
        static_cast<int32_t> (framesToReach),
        100  // timeout ms
    );
}

void CmajorEngine::postEvent (std::string_view endpointID, const std::string& value) {
    if (! impl_->patch) return;
    auto jsonValue = choc::value::Value (choc::value::createString (value));
    impl_->patch->sendEventOrValueToPatch (
        cmaj::EndpointID::create (std::string (endpointID)),
        jsonValue,
        0,
        100
    );
}

void CmajorEngine::setAudioCallback (AudioCallback cb) {
    impl_->audioCallback = std::move (cb);
}

uint64_t CmajorEngine::samplesPlayed() const {
    return impl_->samplesPlayed.load();
}

uint64_t CmajorEngine::underruns() const {
    return impl_->underruns.load();
}

void CmajorEngine::resetStats() {
    impl_->samplesPlayed = 0;
    impl_->underruns = 0;
}

} // namespace mgfx
