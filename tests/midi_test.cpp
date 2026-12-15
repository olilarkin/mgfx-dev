#include <mgfx/mgfx_midi.h>

using mgfx::MidiMessage;

constexpr uint8_t note[]{0x92, 60, 110};
constexpr uint8_t truncated[]{0x90, 60};
constexpr uint8_t invalid[]{0xb0, 7, 128};
constexpr uint8_t sysex[]{0xf0, 1, 2, 0xf7};
static_assert(MidiMessage::fromBytes(note).isNoteOn());
static_assert(MidiMessage{0x92, 60, 0}.isNoteOff());
static_assert(MidiMessage{0x82, 60, 64}.isNoteOff());
static_assert(MidiMessage{0xc1, 5}.size() == 2);
static_assert(MidiMessage{0xe0, 0, 64}.size() == 3);
static_assert(MidiMessage{0xf8}.size() == 1);
static_assert(MidiMessage{0xfa}.size() == 1);
static_assert(MidiMessage{0xf2, 1, 2}.size() == 3);
static_assert(!MidiMessage::fromBytes(truncated).size());
static_assert(!MidiMessage::fromBytes(invalid).size());
static_assert(!MidiMessage::fromBytes(sysex).size());
static_assert(!MidiMessage::fromBytes({}).size());

int main() {
    mgfx::MidiQueue queue;
    MidiMessage event;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 1023; ++i)
            if (!queue.push(MidiMessage::fromBytes(note, i))) return 1;
        if (queue.push({0xf8})) return 1;
        for (int i = 0; i < 1023; ++i)
            if (!queue.pop(event) || event.timestampNs != i || event.data1 != 60 ||
                event.data2 != 110 || event.status != 0x92) return 1;
        if (queue.pop(event)) return 1;
    }
#ifdef MGFX_HAS_MIDI
    mgfx::Midi midi;
    midi.refresh();
    if (midi.openInput(midi.inputCount()) || midi.openOutput(midi.outputCount())) return 1;
    if (!midi.inputName(midi.inputCount()).empty() || !midi.outputName(midi.outputCount()).empty())
        return 1;
    if (midi.poll(event) || midi.dropped() || midi.send({0xf8})) return 1;
    midi.closeInput();
    midi.closeOutput();
#endif
    return 0;
}
