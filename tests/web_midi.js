// Exercise the installed Web MIDI wrapper in js_canvas_demo without touching hardware.
const assert = (condition, label) => { if (!condition) throw Error(label); };
let names = ['Keys', 'Keys'];
const packets = [], sent = [], opened = new Set();
globalThis._midiList = () => [names, ['Lights']];
globalThis._midiOpen = id => { opened.add(id); return true; };
globalThis._midiClose = id => opened.delete(id);
globalThis._midiRead = () => packets.shift();
globalThis._midiSend = (id, ...bytes) => { sent.push(bytes.join(',')); return true; };

async function testMidi() {
    let rejected = false;
    try { await navigator.requestMIDIAccess({sysex: true}); }
    catch (e) { rejected = e.name === 'NotSupportedError'; }
    assert(rejected, 'SysEx request');
    const access = await navigator.requestMIDIAccess();
    assert(access.inputs.size === 2 && access.outputs.size === 1 && !opened.size, 'enumeration');
    const [input, other] = access.inputs.values();
    assert(input.id !== other.id, 'duplicate names');
    let message, once = 0, changes = 0;
    access.addEventListener('statechange', e => { if (e.port === input) ++changes; });
    input.addEventListener('midimessage', () => ++once, {once: true});
    input.onmidimessage = e => { message = e; };
    assert(opened.has(input.id) && changes === 1, 'implicit open');
    packets.push([1, 0xf8], [2, 0x90, 60, 127]);
    await new Promise(resolve => setTimeout(resolve, 5));
    assert(message instanceof MIDIMessageEvent && message.target === input, 'event');
    assert(once === 1 && message.data instanceof Uint8Array && message.data.join() === '144,60,127', 'data');
    assert(Number.isFinite(message.timeStamp) && message.timeStamp <= performance.now(), 'timestamp');

    names = [];
    access._refresh();
    assert(!access.inputs.size && !opened.size && input.connection === 'pending', 'disconnect');
    names = ['Keys'];
    access._refresh();
    assert(access.inputs.get(input.id) === input && input.connection === 'open', 'reconnect');
    await input.close();
    assert(!opened.size && changes === 4, 'close');

    const [output] = access.outputs.values();
    output.send(new Uint8Array([0xc0, 3, 0x90, 60, 80]));
    assert(sent.join('/') === '192,3/144,60,80', 'send');
    for (const data of [[0x90], [60, 80], [0xf0, 0xf7], [0x90, 60, 200]]) {
        let failed = false;
        try { output.send(data); } catch { failed = true; }
        assert(failed && sent.length === 2, 'invalid message');
    }
    output.send([0xfa], performance.now() + 5000);
    output.clear();
    output.send([0xf8], performance.now() + 2);
    await new Promise(resolve => setTimeout(resolve, 6));
    assert(sent.length === 3 && sent[2] === '248' && !output._queue.length, 'schedule and clear');
    await output.close();
    assert(!opened.size, 'output closed');
    console.log('Web MIDI passed');
}
testMidi().catch(e => console.error('Web MIDI failed', e.message));
