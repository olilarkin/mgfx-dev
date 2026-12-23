# MIDI and Ableton Link

MGFX includes a local beat clock and a MIDI queue for plugin hosts. To sync
with other apps or access MIDI devices, enable the features you need at build
time. To enable both in a native build, run `make release ABLETON_LINK=1 MIDI=1`
or set `MGFX_ENABLE_LINK=ON` and `MGFX_ENABLE_MIDI=ON` in CMake.

- [Shared beat clock and Ableton Link](#shared-beat-clock-and-ableton-link)
- [MIDI for standalone apps and plugins](#midi-for-standalone-apps-and-plugins)
- [Web MIDI in JavaScript](#web-midi-in-javascript)

## Shared beat clock and Ableton Link

`mgfx::BeatClock` and JavaScript's `mgfx.clock` run locally at 120 BPM by
default. Network synchronization requires a native Link build and an explicit
runtime opt-in.

```js
// After the user enables Link in your UI
if (mgfx.clock.linkAvailable) mgfx.clock.setLinkEnabled(true);

// Capture once per frame. The optional second argument is display latency in ms.
const s = mgfx.clock.capture(4, 0);
const angle = 2 * Math.PI * s.phase / s.quantum;
console.log(s.bpm, s.beat, angle, s.playing, s.linkEnabled, s.peers);
```

Use `setTempo(bpm)` (20–999), `setPlaying(bool)` and `setStartStopSync(bool)`
on the control thread. Snapshots report `timeMs` and `transportTimeMs` in the
clock's monotonic time domain. Use the same quantum on peers and compare
phase in beats. Absolute beat numbers and clock origins can differ.

For a native audio callback and a scripted visualization, create the clock
once before starting audio. Keep it alive until after audio stops.

```cpp
#include <mgfx/mgfx_beat_clock.h>

auto clock = std::make_shared<mgfx::BeatClock>(120);
jsContext.setBeatClock(clock); // Before loading the script

// Audio callback, once per buffer. Supply the time of the first audible
// sample in the clock's domain, or estimate it using known output latency.
auto block = clock->captureAudio(clock->now() + outputLatency, 4);
double beat = block.beatAtFrame(frameIndex, sampleRate);

// Native render callback, once per frame
auto visual = clock->capture(clock->now() + displayLatency, 4);
```

Use microseconds for latency offsets. The host supplies latency estimates.
The clock does not change audio device timing or automatically retime existing
audio playback. Use one audio reader and one UI/control thread per clock.
`JsContext::beatClock()` returns the script's clock if the host prefers to
adopt it. `JsContext::reload()` preserves it.

CMake reuses an existing `Ableton::Link` target or fetches Link 4.1.1 and its
Asio submodule via Git. Set `FETCHCONTENT_SOURCE_DIR_ABLETON_LINK` to an
absolute checkout path with initialized submodules for offline builds.
Review [Ableton's license](https://github.com/Ableton/link/blob/Link-4.1.1/LICENSE.md)
before distributing a Link-enabled build. With `MGFX_BUILD_TESTS=ON`, run
`beat_clock_test --peers` manually to check discovery and phase agreement
between two participants. The regular tests leave networking disabled.

## MIDI for standalone apps and plugins

For a plugin UI hosted by mplug, leave `MGFX_ENABLE_MIDI` off. Include
`<mgfx/mgfx_midi.h>` and keep an `mgfx::MidiQueue` in the processor or another
object that outlives the UI. The host remains responsible for MIDI devices.
This path needs no libremidi dependency in MGFX.

```cpp
// One producer, for example the host's audio callback.
auto event = mgfx::MidiMessage::fromBytes(bytes, timestampNs);
if (event.size()) queue.push(event);  // false on overflow

// One consumer, for example the UI update callback.
queue.process([](const mgfx::MidiMessage& msg) {
    if (msg.isNoteOn()) flashKey(msg.data1, msg.data2);
});
```

For native device access, configure with `-DMGFX_ENABLE_MIDI=ON` and link
`mgfx`. CMake reuses a parent project's `libremidi::libremidi` or `libremidi`
target if defined before MGFX. Otherwise it fetches a pinned revision over
HTTPS. To use a local checkout, set `FETCHCONTENT_SOURCE_DIR_LIBREMIDI` to its
absolute path. Windows builds using the fetched library use WinMM by default.

```cpp
#include <mgfx/mgfx_midi.h>

#ifdef MGFX_HAS_MIDI
mgfx::Midi midi;  // Keep alive for the lifetime of the app.
// During setup, choose a port by inputName(i) or outputName(i).
if (midi.inputCount()) midi.openInput(0);
if (midi.outputCount() && midi.openOutput(0))
    midi.send({0xb0, 7, 100});  // Channel 1, CC 7

// During each UI update
mgfx::MidiMessage msg;
while (midi.poll(msg)) {
    if (msg.isNoteOn()) flashKey(msg.data1, msg.data2);
    if (msg.isNoteOff()) releaseKey(msg.data1);
}
#endif
```

Each session supports one input and one output. Call `refresh()` after device
changes and reselect ports by name. Input includes monotonic nanosecond
timestamps, MIDI clock and transport. Output is immediate. The queue holds
1,023 short MIDI 1.0 messages. If `dropped()` increases, reset any held-note
display in case a note-off was lost. Active sensing is filtered on input.
SysEx and MIDI 2.0 UMP are unsupported.

## Web MIDI in JavaScript

Build with `-DMGFX_ENABLE_MIDI=ON` (`make release MIDI=1`).

```js
if (navigator.requestMIDIAccess) {
    navigator.requestMIDIAccess().then(access => {
        for (const input of access.inputs.values()) {
            input.onmidimessage = ({data, timeStamp}) => {
                const [status, note, velocity] = data;
                if ((status & 0xf0) === 0x90 && velocity)
                    console.log(timeStamp, note, velocity);
            };
        }
    }).catch(console.error);
}
```

Native builds with JavaScript and MIDI enabled expose a subset of the
[Web MIDI API](https://www.w3.org/TR/webmidi/). Trusted local scripts can
access devices without a browser permission prompt. Requesting access lists
ports. Attaching a message listener or calling `output.send(bytes)` opens the
corresponding port. Ports also support explicit `open()` and `close()`.
The runtime checks for device changes once per second and emits
`statechange`. Identical port names are distinguished by enumeration order.

Messages arrive as `Uint8Array` data on the JavaScript thread. Future
`output.send(bytes, performance.now() + delayMs)` calls run on the next
script update after their deadline. Use `output.clear()` to cancel queued
messages. Timing depends on the frame rate. Reloading closes the ports.
Requests with `{sysex: true}` reject. When MIDI is off,
`navigator.requestMIDIAccess` is absent.
