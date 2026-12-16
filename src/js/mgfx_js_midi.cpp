#include "mgfx_js_internal.h"
#include "mgfx_midi.h"

#include <chrono>

namespace mgfx::js_detail {

// Captured by the context's functions. Reloading destroys all open ports.
// Only the script thread touches this table. Device threads write to MidiQueue.
using Ports = std::unordered_map<std::string, std::unique_ptr<Midi>>;

void registerMidiBindings(jsengine::Context& ctx)
{
    auto ports = std::make_shared<Ports>();
    // Keep a single observer for hotplug scans, created only on the first request.
    auto observer = std::make_shared<std::optional<Midi>>();
    registerFunc(ctx, "_midiList", [observer](jsengine::Context& c, jsengine::Value, auto) {
        if (*observer) observer->value().refresh();
        else observer->emplace();
        const auto& devices = observer->value();
        auto result = c.array();
        for (uint32_t direction = 0; direction < 2; ++direction) {
            auto names = c.array();
            const auto count = direction ? devices.outputCount() : devices.inputCount();
            for (uint32_t i = 0; i < count; ++i)
                names.setProperty(i, c.string(direction ? devices.outputName(i) : devices.inputName(i)));
            result.setProperty(direction, names);
        }
        return result;
    });

    registerFunc(ctx, "_midiOpen", [ports](jsengine::Context& c, jsengine::Value, auto args) {
        const auto id = getArgStr(args, 0);
        const bool output = getArg<bool>(args, 1, false);
        const auto name = getArgStr(args, 2);
        int occurrence = getArg<int>(args, 3, 0);
        auto port = std::make_unique<Midi>();
        const auto count = output ? port->outputCount() : port->inputCount();
        for (size_t i = 0; i < count; ++i) {
            if ((output ? port->outputName(i) : port->inputName(i)) != name) continue;
            if (occurrence-- != 0) continue;
            if (!(output ? port->openOutput(i) : port->openInput(i))) break;
            (*ports)[id] = std::move(port);
            return c.boolean(true);
        }
        return c.boolean(false);
    });

    registerFunc(ctx, "_midiClose", [ports](jsengine::Context& c, jsengine::Value, auto args) {
        ports->erase(getArgStr(args, 0));
        return c.undefined();
    });

    registerFunc(ctx, "_midiSend", [ports](jsengine::Context& c, jsengine::Value, auto args) {
        const auto id = getArgStr(args, 0);
        MidiMessage message{static_cast<uint8_t>(getArg<int>(args, 1, 0)),
                            static_cast<uint8_t>(getArg<int>(args, 2, 0)),
                            static_cast<uint8_t>(getArg<int>(args, 3, 0))};
        auto it = ports->find(id);
        return c.boolean(it != ports->end() && it->second->send(message));
    });

    registerFunc(ctx, "_midiRead", [ports](jsengine::Context& c, jsengine::Value, auto args) {
        auto it = ports->find(getArgStr(args, 0));
        MidiMessage event;
        if (it == ports->end() || !it->second->poll(event)) return c.undefined();
        // Return age so the wrapper can use the engine's performance.now() origin.
        using namespace std::chrono;
        const auto ns = duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
        auto packet = c.array();
        packet.setProperty(0u, c.number((ns - event.timestampNs) / 1e6));
        packet.setProperty(1u, c.number(event.status));
        if (event.size() >= 2) packet.setProperty(2u, c.number(event.data1));
        if (event.size() == 3) packet.setProperty(3u, c.number(event.data2));
        return packet;
    });
}

const char midiScript[] = R"JS(
(() => {
    function error(name, message) {
        return Object.assign(new Error(message), {name});
    }

    class MIDIEvents {
        constructor() { this._listeners = new Map(); }
        addEventListener(type, fn, options) {
            if (!fn) return;
            if (!this._listeners.has(type)) this._listeners.set(type, new Map());
            this._listeners.get(type).set(fn, !!options?.once);
            if (type === 'midimessage' && this.type === 'input') this._listen();
        }
        removeEventListener(type, fn) { this._listeners.get(type)?.delete(fn); }
        dispatchEvent(event) {
            event.target = event.currentTarget = this;
            const invoke = fn => {
                try {
                    if (typeof fn === 'function') fn.call(this, event);
                    else fn?.handleEvent(event);
                } catch (e) { console.error(e); }
            };
            invoke(this['on' + event.type]);
            const listeners = this._listeners.get(event.type);
            if (listeners) for (const [fn, once] of [...listeners]) {
                if (!listeners.has(fn)) continue;
                if (once) listeners.delete(fn);
                invoke(fn);
            }
            return true;
        }
    }

    class MIDIMessageEvent {
        constructor(type, init = {}) {
            this.type = type;
            this.data = init.data;
            this.timeStamp = init.timeStamp ?? performance.now();
        }
    }
    class MIDIConnectionEvent {
        constructor(type, {port}) {
            this.type = type;
            this.port = port;
            this.timeStamp = performance.now();
        }
    }

    class MIDIPort extends MIDIEvents {
        constructor(access, type, id, name, occurrence) {
            super();
            Object.assign(this, {type, id, name, manufacturer: '', version: '',
                state: 'connected', connection: 'closed', onstatechange: null});
            this._access = access;
            this._occurrence = occurrence;
        }
        _change() {
            for (const target of [this, this._access])
                target.dispatchEvent(new MIDIConnectionEvent('statechange', {port: this}));
        }
        _open() {
            if (this.connection === 'open') return;
            if (this.state === 'disconnected') {
                this.connection = 'pending';
                return;
            }
            if (!_midiOpen(this.id, this.type === 'output', this.name, this._occurrence))
                throw error('InvalidAccessError', 'Cannot open ' + this.name);
            this.connection = 'open';
            this._change();
        }
        async open() { this._open(); return this; }
        async close() {
            if (this.connection !== 'closed') {
                this.clear?.();
                _midiClose(this.id);
                this.connection = 'closed';
                this._change();
            }
            return this;
        }
    }

    class MIDIInput extends MIDIPort {
        get onmidimessage() { return this._handler ?? null; }
        set onmidimessage(fn) {
            this._handler = fn;
            if (fn) this._listen();
        }
        _listen() { this.open().catch(e => console.warn(e.message)); }
        _tick() {
            // Bound work per update even when the device is continuously sending.
            for (let i = 0; i < 1023 && this.connection === 'open'; i++) {
                const packet = _midiRead(this.id);
                if (!packet) break;
                const age = packet.shift();
                this.dispatchEvent(new MIDIMessageEvent('midimessage', {
                    data: new Uint8Array(packet), timeStamp: performance.now() - age
                }));
            }
        }
    }

    function decode(data) {
        const bytes = Array.from(data);
        if (!bytes.length || bytes.some(b => !Number.isInteger(b) || b < 0 || b > 255))
            throw new TypeError('Expected MIDI bytes');
        const messages = [];
        for (let i = 0; i < bytes.length;) {
            const status = bytes[i++];
            if (status === 0xf0) throw error('InvalidAccessError', 'SysEx is disabled');
            if (status < 128 || [0xf4, 0xf5, 0xf7, 0xf9, 0xfd].includes(status))
                throw new TypeError('Invalid MIDI status');
            const length = status < 0xf0 ? (status >= 0xc0 && status < 0xe0 ? 2 : 3)
                : status === 0xf2 ? 3 : status === 0xf1 || status === 0xf3 ? 2 : 1;
            const message = [status];
            while (message.length < length) {
                if (i === bytes.length || bytes[i] >= 128) throw new TypeError('Expected MIDI data');
                message.push(bytes[i++]);
            }
            messages.push(message);
        }
        return messages;
    }

    class MIDIOutput extends MIDIPort {
        _queue = [];
        send(data, timestamp = 0) {
            if (this.state !== 'connected') throw error('InvalidStateError', 'Disconnected output');
            const messages = decode(data);
            timestamp = Number(timestamp);
            if (!Number.isFinite(timestamp)) throw new TypeError('Invalid MIDI timestamp');
            this._open();
            if (timestamp <= performance.now()) this._send(messages);
            else {
                this._queue.push({timestamp, messages});
                this._queue.sort((a, b) => a.timestamp - b.timestamp);
            }
        }
        _send(messages) {
            for (const bytes of messages)
                if (!_midiSend(this.id, ...bytes)) throw error('InvalidStateError', 'MIDI send failed');
        }
        clear() { this._queue.length = 0; }
        _tick() {
            while (this._queue.length && this._queue[0].timestamp <= performance.now())
                this._send(this._queue.shift().messages);
        }
    }

    class MIDIAccess extends MIDIEvents {
        constructor() {
            super();
            this.inputs = new Map();
            this.outputs = new Map();
            this.sysexEnabled = false;
            this.onstatechange = null;
            this._ports = new Map();
            this._refresh();
            setInterval(() => this._refresh(), 1000);
            setInterval(() => {
                for (const port of this._ports.values()) {
                    if (port.connection !== 'open') continue;
                    try { port._tick(); } catch (e) { console.error(e); }
                }
            }, 1);
        }
        _refresh() {
            const [inputs, outputs] = _midiList();
            const seen = new Set();
            const changed = [];
            for (const [type, names, map, Port] of [
                ['input', inputs, this.inputs, MIDIInput], ['output', outputs, this.outputs, MIDIOutput]
            ]) {
                const counts = new Map();
                for (const name of names) {
                    const n = counts.get(name) || 0;
                    counts.set(name, n + 1);
                    const id = type + ':' + n + ':' + name;
                    seen.add(id);
                    if (map.has(id)) continue;
                    const port = this._ports.get(id) || new Port(this, type, id, name, n);
                    this._ports.set(id, port);
                    map.set(id, port);
                    port.state = 'connected';
                    changed.push(port);
                }
                for (const [id, port] of map) {
                    if (seen.has(id)) continue;
                    map.delete(id);
                    port.state = 'disconnected';
                    if (port.connection === 'open') {
                        _midiClose(id);
                        port.clear?.();
                        port.connection = 'pending';
                    }
                    changed.push(port);
                }
            }
            for (const port of changed) {
                if (port.state === 'connected' && port.connection === 'pending') {
                    try { port._open(); continue; } catch (e) { console.warn(e.message); }
                }
                port._change();
            }
        }
    }

    Object.assign(globalThis, {MIDIAccess, MIDIPort, MIDIInput, MIDIOutput,
        MIDIMessageEvent, MIDIConnectionEvent});
    let access;
    navigator.requestMIDIAccess = async (options = {}) => {
        if (options?.sysex) throw error('NotSupportedError', 'SysEx is unavailable');
        return access ??= new MIDIAccess();
    };
})();
)JS";

} // namespace mgfx::js_detail
