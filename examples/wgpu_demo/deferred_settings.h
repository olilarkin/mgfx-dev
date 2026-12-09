#pragma once
#include <stdbool.h>

// Plain values shared by native controls and the WebGPU browser renderer.
typedef struct MGFXDeferredSettings {
    float timeOfDay;
    float cycleSpeed;
    bool firstPerson;
    float moveSpeed;
    int visualization;
    float exposure;
    bool shadows;
    float shadowBias;
    bool ssao;
    float ssaoRadius;
    float ssaoIntensity;
    float ssaoBias;
    bool ibl;
    float iblDiffuse;
    float iblSpecular;
    bool ssr;
    bool hiZ;
    float ssrDistance;
    float ssrThickness;
    int ssrSteps;
    bool taa;
    float taaBlend;
    bool bloom;
    float bloomThreshold;
    float bloomIntensity;
    bool tiledLighting;
    int tiledLights;
    float ambient;
    float sunIntensity;
    bool lightOrbs;
} MGFXDeferredSettings;

static inline MGFXDeferredSettings MGFXDeferredDefaultSettings(void) {
    MGFXDeferredSettings s;
    s.timeOfDay = 12.f;
    s.cycleSpeed = 1.f;
    s.firstPerson = true;
    s.moveSpeed = 5.f;
    s.visualization = 0;
    s.exposure = 1.f;
    s.shadows = true;
    s.shadowBias = .005f;
    s.ssao = true;
    s.ssaoRadius = .5f;
    s.ssaoIntensity = 1.5f;
    s.ssaoBias = .025f;
    s.ibl = true;
    s.iblDiffuse = .3f;
    s.iblSpecular = 1.f;
    s.ssr = true;
    s.hiZ = true;
    s.ssrDistance = 10.f;
    s.ssrThickness = .1f;
    s.ssrSteps = 64;
    s.taa = true;
    s.taaBlend = .1f;
    s.bloom = true;
    s.bloomThreshold = 2.f;
    s.bloomIntensity = .1f;
    s.tiledLighting = false;
    s.tiledLights = 100;
    s.ambient = .05f;
    s.sunIntensity = 1.5f;
    s.lightOrbs = true;
    return s;
}
