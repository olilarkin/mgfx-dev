#pragma once
#include <stdbool.h>

typedef struct MGFXChladniSettings {
    float frequency, driveLevel;
    bool drive, tour;
    float fundamental, stiffness, aspect;
    int edges;
    float damping, dampingHF, hardness;
    int gridSize, grains;
    float sandSpeed, settle, spread, grainSize, brightness, fieldTint;
    float volume, gain;
} MGFXChladniSettings;

static inline MGFXChladniSettings MGFXChladniPresetSettings(int preset) {
#ifdef __cplusplus
    MGFXChladniSettings s{};
#else
    MGFXChladniSettings s = {0};
#endif
    s.drive = true; s.driveLevel = 0.5f;
    s.fundamental = 18; s.stiffness = 1; s.aspect = 1;
    s.damping = 0.6f; s.dampingHF = 1.2f; s.hardness = 6000;
    switch (preset) {
        case 1: s.fundamental = 9; s.damping = 0.35f; s.dampingHF = 0.5f; s.hardness = 2500; break;
        case 2: s.fundamental = 55; s.damping = 1.5f; s.dampingHF = 0.8f; s.hardness = 9000; break;
        case 3: s.fundamental = 30; s.edges = 1; s.damping = 12; s.dampingHF = 14; s.hardness = 3000; break;
        case 4: s.fundamental = 95; s.stiffness = 0.5f; s.edges = 1; s.damping = 5; s.dampingHF = 3; s.hardness = 1800; break;
        default: break;
    }
    // Mode (4,2): free indices (4,2), pinned indices (5,3).
    float k = s.edges ? 34.f : 20.f;
    s.frequency = s.fundamental * (preset == 4 ? 5.8309519f : k);
    s.gridSize = 64; s.grains = 200000;
    s.sandSpeed = 0.006f; s.settle = 0.2f; s.spread = 0.15f;
    s.grainSize = 1.1f; s.brightness = 0.14f; s.fieldTint = 0.35f;
    s.volume = 0.8f; s.gain = 1;
    return s;
}
