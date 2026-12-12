#include "bridge.h"
#include <LabSound/LabSound.h>
#include <LabSound/core/AudioBus.h>
#include <algorithm>
#include <vector>

struct Graph {
    static constexpr uint32_t quantum = lab::AudioNode::ProcessingSizeInFrames;
    lab::AudioContext context{true};
    lab::AudioBus block{1, quantum};
    std::vector<std::shared_ptr<lab::AudioNode>> nodes;
    uint32_t cursor = quantum;

    explicit Graph(float rate) {
        lab::AudioStreamConfig out{};
        out.desired_channels = 1;
        out.desired_samplerate = rate;
        auto device = std::make_shared<lab::AudioDevice_Null>(lab::AudioStreamConfig{}, out);
        auto dest = std::make_shared<lab::AudioDestinationNode>(context, device);
        context.setDestinationNode(dest);
        block.setSampleRate(rate);
        nodes.push_back(dest);
    }
};

Graph* wa_create(float rate) {
    // Default trace logging writes to stderr for every offline quantum.
    log_set_level(LOGLEVEL_WARN);
    return new Graph(rate);
}
void wa_destroy(Graph* g) { delete g; }

uint32_t wa_node(Graph* g, bool oscillator) {
    if (oscillator) {
        auto osc = std::make_shared<lab::OscillatorNode>(g->context);
        osc->setType(lab::OscillatorType::SINE);
        g->nodes.push_back(osc);
    } else {
        g->nodes.push_back(std::make_shared<lab::GainNode>(g->context));
    }
    return static_cast<uint32_t>(g->nodes.size() - 1);
}

bool wa_connect(Graph* g, uint32_t src, uint32_t dst) {
    if (!src || src >= g->nodes.size() || dst >= g->nodes.size()) return false;
    if (dst && !std::dynamic_pointer_cast<lab::GainNode>(g->nodes[dst])) return false;
    g->context.connect(g->nodes[dst], g->nodes[src]);
    return true;
}

bool wa_param(Graph* g, uint32_t id, float value, double time, bool ramp) {
    if (!id || id >= g->nodes.size()) return false;
    auto osc = std::dynamic_pointer_cast<lab::OscillatorNode>(g->nodes[id]);
    auto param = osc ? osc->frequency() : std::static_pointer_cast<lab::GainNode>(g->nodes[id])->gain();
    if (ramp) param->linearRampToValueAtTime(value, static_cast<float>(time));
    else param->setValueAtTime(value, static_cast<float>(time));
    return true;
}

bool wa_schedule(Graph* g, uint32_t id, double time, bool start) {
    if (id >= g->nodes.size()) return false;
    auto osc = std::dynamic_pointer_cast<lab::OscillatorNode>(g->nodes[id]);
    if (!osc) return false;
    if (start) osc->start(static_cast<float>(time));
    else osc->stop(static_cast<float>(time));
    return true;
}

bool wa_render(Graph* g, float* mono, uint32_t frames) {
    // offlineRender overwrites a single quantum on each iteration. Consume
    // exactly one at a time and retain the unused tail across host callbacks.
    while (frames) {
        if (g->cursor == Graph::quantum) {
            g->context.destinationNode()->offlineRender(&g->block, Graph::quantum);
            g->cursor = 0;
        }
        auto count = std::min(frames, Graph::quantum - g->cursor);
        std::copy_n(g->block.channel(0)->data() + g->cursor, count, mono);
        g->cursor += count;
        mono += count;
        frames -= count;
    }
    return true;
}
