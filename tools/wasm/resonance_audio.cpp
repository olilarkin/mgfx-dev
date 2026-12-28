// ResonanceAudio for browsers: LabSound's ResonanceScene as a WebAssembly module
// of its own (resonance_audio.wasm), one instance per scene, which an
// AudioWorklet runs. The worklet and its loader are in
// src/js/mgfx_js_webaudio_web.cpp. No JavaScript is generated for the module.
//
// The filters of the ambient and reverberant profiles are not in the module but
// in files beside it, so that a page only downloads the ones it uses.

#include "mgfx_js_resonance.h"
#include "api/resonance_audio_api.h"
#include <emscripten.h>
#include <array>
#include <cstdint>
#include <exception>
#include <memory>
#include <vector>

namespace {
using Scene = lab::ResonanceScene;
constexpr size_t blockSize = Scene::BlockSize;

std::unique_ptr<Scene> scene;
std::vector<float> samples;          // a block for each source
std::vector<const float*> inputs;    // null where the source has no input
std::vector<uint8_t> connected;      // written by the worklet
std::array<float, 2 * blockSize> output;
std::array<float, 16> values;
std::array<char, 32> name;

// All sources are in use from the start: the page picks the indices.
void allocateSources() {
    while (scene->createSource() >= 0) {}
}
} // namespace

extern "C" {
// `count` 16-bit samples, only read by createScene()
EMSCRIPTEN_KEEPALIVE int setFilters(int profile, const int16_t* data, size_t count) {
    return vraudio::SetBinauralProfileFilters(static_cast<vraudio::BinauralProfile>(profile), data, count);
}
// order: 1 to 3. profile: as in lab::ResonanceScene::Profile
EMSCRIPTEN_KEEPALIVE int createScene(double sampleRate, int maxSources, int order, int profile) {
    try {
        scene = std::make_unique<Scene>(sampleRate, maxSources, static_cast<Scene::Quality>(order - 1),
                                        static_cast<Scene::Profile>(profile));
    } catch (const std::exception&) {
        return 0;
    }
    allocateSources();
    const auto count = static_cast<size_t>(maxSources);
    samples.resize(count * blockSize);
    inputs.resize(count);
    connected.resize(count);
    return 1;
}
EMSCRIPTEN_KEEPALIVE float* sceneInputs() { return samples.data(); }
EMSCRIPTEN_KEEPALIVE uint8_t* sceneConnected() { return connected.data(); }
EMSCRIPTEN_KEEPALIVE float* sceneOutput() { return output.data(); }
EMSCRIPTEN_KEEPALIVE float* sceneValues() { return values.data(); }
EMSCRIPTEN_KEEPALIVE char* sceneName() { return name.data(); }

// Sets the property in sceneName(), zero-terminated, to `count` of sceneValues().
// "create" gives the source its default settings.
EMSCRIPTEN_KEEPALIVE int setProperty(int source, size_t count) {
    try {
        const std::string_view key(name.data());
        if (key == "create") {
            scene->destroySource(source);
            allocateSources();
            return 1;
        }
        return count <= values.size() && mgfx::setResonanceProperty(*scene, key, source, {values.data(), count});
    } catch (const std::exception&) {
        return 0;
    }
}

// Returns 0 if there is nothing to hear.
EMSCRIPTEN_KEEPALIVE int renderScene() {
    for (size_t i = 0; i < inputs.size(); ++i) inputs[i] = connected[i] ? &samples[i * blockSize] : nullptr;
    return scene->render(inputs.data(), output.data(), output.data() + blockSize);
}
}
