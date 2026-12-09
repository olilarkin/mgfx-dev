#pragma once
#include <stdbool.h>
#include <stdint.h>

// Plain value interface shared by the GPU demo and the native Swift controls.
typedef struct MGFXSynthSettings {
    int32_t scale, chord, pattern, division;
    bool arpeggiator, resonance;
    float tempo, resonanceAmount, volume, damping;
} MGFXSynthSettings;

static inline MGFXSynthSettings MGFXSynthDefaultSettings(void) {
    MGFXSynthSettings value = {0, 0, 0, 1, false, false, 120.f, 0.5f, 0.7f, 0.f};
    return value;
}
