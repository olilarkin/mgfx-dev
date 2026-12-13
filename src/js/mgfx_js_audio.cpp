#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "mgfx_audio.h"

namespace mgfx {
using namespace js_detail;

#ifdef MGFX_HAS_SFX
// Helper to create a new SoundEffect JS object with private data
jsengine::Value JsContext::Impl::createSoundObject(jsengine::Context& c, SoundEffect* sfx) {
    auto obj = c.newInstance(soundClass);
    obj.setPrivateData(sfx);
    return obj;
}

void JsContext::Impl::registerSfxBindings()
{
    auto& ctx = *jsContext;
    // Initialize the sound effects engine lazily
    registerFunc(ctx, "_sfx_init", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (!sfxEngine) {
            sfxEngine = std::make_unique<SfxEngine>();
        }
        return c.boolean(sfxEngine && sfxEngine->isValid());
    });

    // Load a WAV file - returns JS object with private data
    // Supports res:// paths (via ResourceManager) and filesystem paths
    registerFunc(ctx, "_sfx_load", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto path = getArgStr(args, 0, "");
        if (path.empty()) return c.undefined();

        // Ensure engine is initialized
        if (!sfxEngine) {
            sfxEngine = std::make_unique<SfxEngine>();
        }
        if (!sfxEngine->isValid()) return c.undefined();

        std::unique_ptr<SoundEffect> sfx;

        // Check for res:// prefix - use ResourceManager
        if (path.substr(0, 6) == "res://" && resourceManager) {
            sfx = sfxEngine->loadAudio(*resourceManager, path);
        } else {
            // Resolve path relative to script base path
            std::filesystem::path fullPath = path;
            if (!fullPath.is_absolute()) {
                fullPath = basePath_ / path;
            }
            sfx = sfxEngine->loadAudio(fullPath.string());
        }

        if (!sfx || !sfx->isValid()) {
            return c.undefined();
        }

        return createSoundObject(c, sfx.release());
    });

    // Play a sound
    registerFunc(ctx, "_sfx_play", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* sfx = args.empty() ? nullptr : args[0].getPrivateData<SoundEffect>();
        auto volume = getArg<double>(args, 1, 1.0);
        if (sfxEngine && sfx) {
            sfxEngine->play(sfx, static_cast<float>(volume));
        }
        return c.undefined();
    });

    // Check if a sound is valid
    registerFunc(ctx, "_sfx_isValid", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* sfx = args.empty() ? nullptr : args[0].getPrivateData<SoundEffect>();
        if (sfx) {
            return c.boolean(sfx->isValid());
        }
        return c.boolean(false);
    });

    // Get sound duration
    registerFunc(ctx, "_sfx_duration", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* sfx = args.empty() ? nullptr : args[0].getPrivateData<SoundEffect>();
        if (sfx) {
            return c.number(sfx->duration());
        }
        return c.number(0);
    });

    // Set master volume
    registerFunc(ctx, "_sfx_setMasterVolume", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto volume = getArg<double>(args, 0, 1.0);
        if (sfxEngine) {
            sfxEngine->setMasterVolume(static_cast<float>(volume));
        }
        return c.undefined();
    });

    // Get master volume
    registerFunc(ctx, "_sfx_getMasterVolume", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (sfxEngine) {
            return c.number(sfxEngine->masterVolume());
        }
        return c.number(1.0);
    });

    // Stop all sounds
    registerFunc(ctx, "_sfx_stopAll", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (sfxEngine) {
            sfxEngine->stopAll();
        }
        return c.undefined();
    });

    // Unload a sound - now a no-op, GC handles cleanup via finalizer
    registerFunc(ctx, "_sfx_unload", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Get last error
    registerFunc(ctx, "_sfx_lastError", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (sfxEngine) {
            return c.string(sfxEngine->lastError());
        }
        return c.string("Not initialized");
    });
}
#endif

const char js_detail::audioScript[] = R"JS(// Audio class - Simple sound effects for games
// NOTE: Requires MGFX_HAS_SFX=ON
class Audio {
    constructor() {
        this._native = null;
    }

    // Load a WAV file and return an Audio object
    // Usage: const sound = Audio.load('sound.wav');
    static load(path) {
        // Check if SFX support is available
        if (typeof _sfx_load !== 'function') {
            console.log('Audio: SFX support not available. Ensure MGFX_ENABLE_SFX=ON');
            return new Audio();
        }
        const audio = new Audio();
        audio._native = _sfx_load(path);
        if (!audio._native) {
            console.log('Audio: Failed to load ' + path);
        }
        return audio;
    }

    // Check if sound loaded successfully
    get isValid() {
        return this._native && (typeof _sfx_isValid === 'function') && _sfx_isValid(this._native);
    }

    // Get duration in seconds
    get duration() {
        if (!this._native || typeof _sfx_duration !== 'function') return 0;
        return _sfx_duration(this._native);
    }

    // Play the sound (fire-and-forget)
    // volume: 0.0 to 1.0 (default 1.0)
    play(volume = 1.0) {
        if (this._native && typeof _sfx_play === 'function') {
            _sfx_play(this._native, volume);
        }
    }

    // Unload - now a no-op, GC handles cleanup
    unload() {
        this._native = null;
    }

    // Set master volume for all sounds (0.0 to 1.0)
    static setMasterVolume(volume) {
        if (typeof _sfx_setMasterVolume === 'function') {
            _sfx_setMasterVolume(volume);
        }
    }

    // Get current master volume
    static getMasterVolume() {
        if (typeof _sfx_getMasterVolume === 'function') {
            return _sfx_getMasterVolume();
        }
        return 1.0;
    }

    // Stop all currently playing sounds
    static stopAll() {
        if (typeof _sfx_stopAll === 'function') {
            _sfx_stopAll();
        }
    }

    // Get last error message
    static getLastError() {
        if (typeof _sfx_lastError === 'function') {
            return _sfx_lastError();
        }
        return 'SFX not available';
    }
}

)JS";

// ─────────────────────────────────────────────────────────────────────────────
// Audio Data Bridge JS Bindings
// ─────────────────────────────────────────────────────────────────────────────

void registerAudioBridgeBindings(JsContext& js, AudioDataBridge& bridge, const char* name)
{
    // Capture bridge pointer directly in lambdas — no global static map needed.
    // When this JsContext is destroyed, its jsengine::Context is destroyed too,
    // which cleans up all registered functions and their captured pointers.
    AudioDataBridge* bp = &bridge;

    // Access the internal jsengine context directly (friend function)
    auto& ctx = *js.impl_->jsContext;
    std::string prefix = std::string("_audio_") + name + "_";

    // Register getter for FFT size
    registerFunc(ctx, (prefix + "getFftSize").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->fftSize()));
    });

    // Register getter for waveform size
    registerFunc(ctx, (prefix + "getWaveformSize").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->waveformSize()));
    });

    // Register getter for number of channels
    registerFunc(ctx, (prefix + "getNumChannels").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->numChannels()));
    });

    // Register getter for custom data size
    registerFunc(ctx, (prefix + "getCustomDataSize").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->customDataSize()));
    });

    // Register getter for frame counter (for change detection)
    registerFunc(ctx, (prefix + "getFrameCounter").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->frameCounter()));
    });

    // Register getter for FFT data (returns Float32Array via bulk copy)
    registerFunc(ctx, (prefix + "getFFT").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int channel = args.empty() ? 0 : static_cast<int>(args[0].toNumber());

        size_t count = 0;
        const float* data = bp->readFFTPtr(static_cast<size_t>(channel), count);
        if (!data || count == 0) return c.undefined();

        return c.newArrayBuffer(data, count * sizeof(float));
    });

    // Register getter for waveform data (returns Float32Array via bulk copy)
    registerFunc(ctx, (prefix + "getWaveform").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int channel = args.empty() ? 0 : static_cast<int>(args[0].toNumber());

        size_t count = 0;
        const float* data = bp->readWaveformPtr(static_cast<size_t>(channel), count);
        if (!data || count == 0) return c.undefined();

        return c.newArrayBuffer(data, count * sizeof(float));
    });

    // Register getter for custom data (returns Float32Array via bulk copy)
    registerFunc(ctx, (prefix + "getCustomData").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        size_t count = 0;
        const float* data = bp->readCustomPtr(count);
        if (!data || count == 0) return c.undefined();

        return c.newArrayBuffer(data, count * sizeof(float));
    });

    // Create JavaScript wrapper object
    std::string jsCode = R"(
        globalThis.)" + std::string(name) + R"( = {
            _lastFrameCounter: 0,

            get fftSize() { return )" + prefix + R"(getFftSize(); },
            get waveformSize() { return )" + prefix + R"(getWaveformSize(); },
            get numChannels() { return )" + prefix + R"(getNumChannels(); },
            get customDataSize() { return )" + prefix + R"(getCustomDataSize(); },
            get frameCounter() { return )" + prefix + R"(getFrameCounter(); },

            hasNewData() {
                const current = this.frameCounter;
                if (current !== this._lastFrameCounter) {
                    this._lastFrameCounter = current;
                    return true;
                }
                return false;
            },

            getFFT(channel = 0) {
                const buf = )" + prefix + R"(getFFT(channel);
                return buf ? new Float32Array(buf) : null;
            },

            getWaveform(channel = 0) {
                const buf = )" + prefix + R"(getWaveform(channel);
                return buf ? new Float32Array(buf) : null;
            },

            getCustomData() {
                const buf = )" + prefix + R"(getCustomData();
                return buf ? new Float32Array(buf) : null;
            }
        };
    )";

    js.run(jsCode);
}

} // namespace mgfx

#endif // MGFX_HAS_JS
