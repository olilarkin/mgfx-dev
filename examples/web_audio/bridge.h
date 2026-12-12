// Both executables implement this synchronous, single-owner ABI.
// Handle 0 is the destination. Each source/gain has one exposed AudioParam.
#pragma once
#include <cstdint>
struct Graph;
extern "C" {
Graph* wa_create(float sampleRate);
void wa_destroy(Graph*);
uint32_t wa_node(Graph*, bool oscillator);
bool wa_connect(Graph*, uint32_t source, uint32_t destination);
bool wa_param(Graph*, uint32_t id, float value, double time, bool ramp);
bool wa_schedule(Graph*, uint32_t id, double time, bool start);
bool wa_render(Graph*, float* mono, uint32_t frames);
}
