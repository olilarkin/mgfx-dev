#pragma once

#include "mgfx_sender_queue.h"
#include <cstdint>
#include <span>

#ifdef MGFX_HAS_MIDI
#include "mgfx_types.h"
#include <memory>
#include <string_view>
#endif

namespace mgfx {

/// One complete short MIDI 1.0 message. Channel numbers in the status byte are zero-based.
struct MidiMessage {
    uint8_t status = 0;
    uint8_t data1 = 0;
    uint8_t data2 = 0;
    int64_t timestampNs = 0; ///< Monotonic input time. Output is immediate.

    /// Decode one complete packet. Invalid packets return a message with size() == 0.
    static constexpr MidiMessage fromBytes(std::span<const uint8_t> bytes, int64_t timeNs = 0) {
        if (bytes.empty() || bytes.size() > 3) return {};
        MidiMessage event{bytes[0]};
        if (bytes.size() > 1) event.data1 = bytes[1];
        if (bytes.size() > 2) event.data2 = bytes[2];
        event.timestampNs = timeNs;
        return event.size() == static_cast<int>(bytes.size()) ? event : MidiMessage{};
    }

    /// Wire length, or zero for invalid, reserved or SysEx messages.
    constexpr int size() const {
        if (status < 0x80) return 0;
        if (status >= 0xf0) {
            switch (status) {
                case 0xf1: case 0xf3: return data1 < 128 ? 2 : 0;
                case 0xf2: return data1 < 128 && data2 < 128 ? 3 : 0;
                case 0xf6: case 0xf8: case 0xfa: case 0xfb:
                case 0xfc: case 0xfe: case 0xff: return 1;
                default: return 0;
            }
        }
        if (data1 >= 128) return 0;
        if (status >= 0xc0 && status < 0xe0) return 2;
        return data2 < 128 ? 3 : 0;
    }

    constexpr bool isNoteOn() const { return (status & 0xf0) == 0x90 && data2 != 0; }
    constexpr bool isNoteOff() const {
        return (status & 0xf0) == 0x80 || ((status & 0xf0) == 0x90 && data2 == 0);
    }
};

/// One producer, one consumer. Available to host-fed plugin UIs without libremidi.
using MidiQueue = Sender<MidiMessage, 1024>;

#ifdef MGFX_HAS_MIDI
/// One input and one output. Call public methods on one control/UI thread.
/// Constructing a session enumerates devices but opens no ports.
class MGFX_API Midi {
public:
    Midi();
    ~Midi();
    Midi(const Midi&) = delete;
    Midi& operator=(const Midi&) = delete;

    /// Refresh the port snapshot. Invalidates name views and indices, leaves open ports alone.
    void refresh();
    size_t inputCount() const;
    size_t outputCount() const;
    std::string_view inputName(size_t index) const;
    std::string_view outputName(size_t index) const;

    bool openInput(size_t index);
    bool openOutput(size_t index);
    void closeInput();
    void closeOutput();

    /// Drain from the UI thread. Closing the input discards pending messages.
    bool poll(MidiMessage& message);
    /// New messages dropped since the input was opened because the queue was full.
    uint32_t dropped() const;
    bool send(MidiMessage message);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
#endif

} // namespace mgfx
