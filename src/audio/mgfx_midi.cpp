#include "mgfx_midi.h"

#include <libremidi/libremidi.hpp>
#include <exception>
#include <vector>

namespace mgfx {

struct Midi::Impl {
    libremidi::observer observer{libremidi::observer_configuration{.track_virtual = true}};
    std::vector<libremidi::input_port> inputs;
    std::vector<libremidi::output_port> outputs;
    MidiQueue queue;
    std::atomic<uint32_t> dropped{0};
    // Destroy the input before anything its callback uses.
    std::unique_ptr<libremidi::midi_in> input;
    std::unique_ptr<libremidi::midi_out> output;
};

Midi::Midi() : impl_(std::make_unique<Impl>()) { refresh(); }
Midi::~Midi() = default;

void Midi::refresh() {
    impl_->inputs = impl_->observer.get_input_ports();
    impl_->outputs = impl_->observer.get_output_ports();
}

size_t Midi::inputCount() const { return impl_->inputs.size(); }
size_t Midi::outputCount() const { return impl_->outputs.size(); }

static std::string_view portName(const libremidi::port_information& port) {
    return port.display_name.empty() ? port.port_name : port.display_name;
}

std::string_view Midi::inputName(size_t index) const {
    return index < inputCount() ? portName(impl_->inputs[index]) : std::string_view{};
}

std::string_view Midi::outputName(size_t index) const {
    return index < outputCount() ? portName(impl_->outputs[index]) : std::string_view{};
}

bool Midi::openInput(size_t index) {
    if (index >= inputCount()) return false;
    closeInput();
    libremidi::input_configuration config;
    config.timestamps = libremidi::timestamp_mode::SystemMonotonic;
    config.ignore_timing = false;
    config.on_message = [state = impl_.get()](libremidi::message&& message) {
        const auto event = MidiMessage::fromBytes(message.bytes, message.timestamp);
        if (event.status && !state->queue.push(event))
            state->dropped.fetch_add(1, std::memory_order_relaxed);
    };
    // Port identifiers belong to the observer's backend. Explicit backend
    // constructors can throw if that backend is no longer available.
    try {
        auto input = std::make_unique<libremidi::midi_in>(
            config, libremidi::midi_in_configuration_for(impl_->observer));
        if (input->open_port(impl_->inputs[index], "MGFX input").is_set()) return false;
        impl_->input = std::move(input);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool Midi::openOutput(size_t index) {
    if (index >= outputCount()) return false;
    closeOutput();
    try {
        auto output = std::make_unique<libremidi::midi_out>(
            libremidi::output_configuration{}, libremidi::midi_out_configuration_for(impl_->observer));
        if (output->open_port(impl_->outputs[index], "MGFX output").is_set()) return false;
        impl_->output = std::move(output);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

void Midi::closeInput() {
    impl_->input.reset();
    impl_->queue.clear();
    impl_->dropped.store(0, std::memory_order_relaxed);
}

void Midi::closeOutput() { impl_->output.reset(); }
bool Midi::poll(MidiMessage& message) { return impl_->queue.pop(message); }
uint32_t Midi::dropped() const { return impl_->dropped.load(std::memory_order_relaxed); }

bool Midi::send(MidiMessage message) {
    const int size = message.size();
    if (!impl_->output || !size) return false;
    const uint8_t bytes[]{message.status, message.data1, message.data2};
    return !impl_->output->send_message(bytes, static_cast<size_t>(size)).is_set();
}

} // namespace mgfx
