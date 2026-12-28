#pragma once

// The setters of ResonanceAudio in scripts, by the names that
// mgfx_js_webaudio_api.h gives them. For a lab::ResonanceAudioNode
// (mgfx_js_webaudio.cpp) or a lab::ResonanceScene (tools/wasm/resonance_audio.cpp).

#include "LabSound/resonance/ResonanceScene.h"
#include <cmath>
#include <span>
#include <string_view>

namespace mgfx {
// Returns false if there is no such setter, or not with these values. Throws what
// the scene throws.
template <typename SceneType>
bool setResonanceProperty(SceneType& scene, std::string_view key, int source, std::span<const float> v) {
    using Scene = lab::ResonanceScene;
    for (float value : v)
        if (!std::isfinite(value)) return false;
    const auto point = [&v](size_t i) { return lab::FloatPoint3D{v[i], v[i + 1], v[i + 2]}; };
    const auto has = [&](std::string_view name, size_t count) { return key == name && v.size() == count; };
    if (has("destroy", 0)) scene.destroySource(source);
    else if (has("listenerPosition", 3)) scene.setListenerPosition(point(0));
    else if (has("listenerOrientation", 6)) scene.setListenerOrientation(point(0), point(3));
    else if (has("room", 16)) {
        Scene::Room room;
        room.position = point(0);
        room.dimensions = point(3);
        Scene::Material* walls[] = {&room.left, &room.right, &room.down, &room.up, &room.front, &room.back};
        for (size_t i = 0; i < 6; ++i) {
            if (v[6 + i] < 0 || v[6 + i] > static_cast<float>(Scene::Material::Uniform)) return false;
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
    else return false;
    return true;
}
} // namespace mgfx
