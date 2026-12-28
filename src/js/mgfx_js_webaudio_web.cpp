// Web Audio for scripts in a browser build. Scripts run in QuickJS, inside the
// module, and cannot reach the page's objects. This hands the calls of the
// classes in mgfx_js_webaudio_api.h to a real AudioContext in the page, which
// renders on the browser's own audio thread, worklets included.

#include "mgfx_js_webaudio_api.h"
#include <emscripten.h>
#include <jsengine/jsengine.h>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace mgfx {
namespace {
using Args = std::span<const jsengine::Value>;
using jsengine::Value;

// What a request left in Module.mgfxAudio.result
enum Result { Undefined, Number, Text, Buffer, TextAndBuffers };

EM_JS_DEPS(mgfx_web_audio, "$UTF8ToString,$stringToNewUTF8");

EM_JS(void, mgfxAudioInstall, (), {
    if (Module.mgfxAudio) return;
    const UNDEFINED = 0, NUMBER = 1, TEXT = 2, BUFFER = 3, TEXT_AND_BUFFERS = 4;
    const rate = 48000;
    const graphs = new Map();
    const microphones = new Map();  // id -> {owner, stream}
    const owners = new Set();       // script contexts that are alive
    const requests = new Map();     // token -> {owner, result: {error, text, buffers} once settled}
    let next = 1;

    // Results of promises are kept until the script asks for them, or ends.
    const track = (owner, promise) => {
        const token = next++;
        const request = {owner, result: undefined};
        requests.set(token, request);
        promise.then((value) => { request.result = value; },
                     (e) => { request.result = {error: String(e && e.message || e)}; });
        return token;
    };

    // A context may only start once the user has interacted with the page. The
    // script sees its events in the next frame, after the browser handler has
    // returned, so also try from within the handlers until it has started.
    const gestures = ["pointerdown", "pointerup", "click", "touchend", "keydown"];
    const createGraph = (owner) => {
        const context = new AudioContext({sampleRate: rate, latencyHint: "interactive"});
        const graph = {owner, context, nodes: [context.destination], state: new Map(), wanted: false};
        graph.unlock = () => {
            if (graph.wanted && context.state === "suspended") context.resume().catch(() => {});
        };
        for (const type of gestures) document.addEventListener(type, graph.unlock, true);
        const id = next++;
        graphs.set(id, graph);
        return id;
    };
    const closeGraph = (id) => {
        const graph = graphs.get(id);
        if (!graph) return;
        graphs.delete(id);
        for (const type of gestures) document.removeEventListener(type, graph.unlock, true);
        graph.context.close().catch(() => {});
    };

    const addNode = (graph, node, state) => {
        graph.nodes.push(node);
        if (state) graph.state.set(node, state);
        return graph.nodes.length - 1;
    };

    const addModule = (context, code) => {
        // A page opened as a file has no origin that its blobs could be loaded from.
        const url = location.protocol === "file:"
            ? "data:text/javascript;charset=utf-8," + encodeURIComponent(code)
            : URL.createObjectURL(new Blob([code], {type: "text/javascript"}));
        return context.audioWorklet.addModule(url).finally(() => URL.revokeObjectURL(url));
    };

    // ResonanceAudio: resonance_audio.wasm (tools/wasm/resonance_audio.cpp), in a
    // worklet. This function is the worklet's source; it runs in its scope.
    const resonanceWorklet = () => {
        const BLOCK = 128;
        registerProcessor("mgfx-resonance-audio", class extends AudioWorkletProcessor {
            constructor({processorOptions}) {
                super();
                this.port.onmessage = ({data}) => this.update(data);
                this.load(processorOptions).then(
                    () => this.port.postMessage({}),
                    (e) => this.port.postMessage({error: String(e && e.message || e)}));
            }
            async load({wasm, filters, profile, order, maxSources}) {
                const module = await WebAssembly.compile(wasm);
                // The module does no I/O. What it imports is only for messages and aborts.
                const imports = {};
                for (const {module: from, name} of WebAssembly.Module.imports(module)) {
                    imports[from] = imports[from] || {};
                    imports[from][name] = () => 0;
                }
                const {exports: scene} = await WebAssembly.instantiate(module, imports);
                scene._initialize();
                let data = 0;
                if (filters) {
                    data = scene.malloc(filters.byteLength);
                    new Uint8Array(scene.memory.buffer).set(new Uint8Array(filters), data);
                    if (!scene.setFilters(profile, data, filters.byteLength / 2)) throw Error("Invalid filters");
                }
                if (!scene.createScene(sampleRate, maxSources, order, profile)) throw Error("Cannot create the renderer");
                scene.free(data);
                this.maxSources = maxSources;
                this.scene = scene;
            }
            // Memory that grows gets a new buffer.
            views() {
                const {scene} = this;
                const {buffer} = scene.memory;
                if (this.buffer === buffer) return;
                this.buffer = buffer;
                this.inputs = Array.from({length: this.maxSources},
                    (_, i) => new Float32Array(buffer, scene.sceneInputs() + i * BLOCK * 4, BLOCK));
                this.connected = new Uint8Array(buffer, scene.sceneConnected(), this.maxSources);
                this.outputs = [0, 1].map((i) => new Float32Array(buffer, scene.sceneOutput() + i * BLOCK * 4, BLOCK));
                this.values = new Float32Array(buffer, scene.sceneValues(), 16);
                this.name = new Uint8Array(buffer, scene.sceneName(), 32);
            }
            update(settings) {
                for (const [name, source, values] of settings) {
                    this.views();
                    for (let i = 0; i <= name.length; i++) this.name[i] = name.charCodeAt(i) || 0;
                    this.values.set(values);
                    this.scene.setProperty(source, values.length);
                }
                this.port.postMessage({});
            }
            process(inputs, [output]) {
                if (!this.scene || output[0].length !== BLOCK) return true;
                this.views();
                for (let i = 0; i < this.maxSources; i++) {
                    const channel = inputs[i][0];
                    this.connected[i] = channel ? 1 : 0;
                    if (channel) this.inputs[i].set(channel);
                }
                if (this.scene.renderScene()) {
                    output[0].set(this.outputs[0]);
                    output[1].set(this.outputs[1]);
                }
                return true;
            }
        });
    };

    // Files next to the runtime. A page with everything inside has them in
    // Module.mgfxFiles, as functions that return a promise of the bytes.
    const files = new Map();
    const load = (name) => {
        if (!files.has(name)) {
            const inside = Module.mgfxFiles && Module.mgfxFiles[name];
            const bytes = inside ? inside() : fetch(locateFile(name)).then((response) => {
                if (!response.ok) throw Error(name + ": HTTP " + response.status);
                return response.arrayBuffer();
            });
            files.set(name, bytes);
            bytes.catch(() => files.delete(name));
        }
        return files.get(name);
    };

    const profiles = ["sadie", "direct", "ambient", "reverberant"];
    const createScene = (graph, name, maxSources, order) => {
        const profile = profiles.indexOf(name);
        if (profile < 0 || ![1, 2, 3].includes(order)) return;
        if (!Number.isInteger(maxSources) || maxSources < 1 || maxSources > 256) return;
        const {context} = graph;
        const output = context.createGain();
        // The renderer takes a while to load. Until then connections go to the
        // inputs' gain nodes, and settings wait in `pending`.
        const scene = {
            maxSources, output, node: null, inputs: [], used: [],
            pending: new Map(), busy: true,  // a batch is on its way, or the renderer is
        };
        const start = async () => {
            if (!graph.resonance) graph.resonance = addModule(context, "(" + resonanceWorklet + ")()");
            const [wasm, filters] = await Promise.all([load("resonance_audio.wasm"),
                profile >= 2 ? load("resonance_" + name + ".bin") : null, graph.resonance]);
            if (context.state === "closed") return {};
            const node = scene.node = new AudioWorkletNode(context, "mgfx-resonance-audio", {
                numberOfInputs: maxSources, numberOfOutputs: 1, outputChannelCount: [2],
                channelCount: 1, channelCountMode: "explicit",
                processorOptions: {wasm, filters, profile, order, maxSources},
            });
            scene.inputs.forEach((input, i) => input.connect(node, 0, i));
            node.connect(output);
            return new Promise((resolve, reject) => {
                node.port.onmessage = ({data}) => {
                    if (data.error) return reject(Error(data.error));
                    scene.busy = false;
                    sendSettings(scene);
                    resolve({});
                };
                node.onprocessorerror = () => {
                    console.error("ResonanceAudio: the renderer failed");
                    reject(Error("The renderer failed"));
                };
            });
        };
        scene.ready = start();
        scene.ready.catch(() => {});  // the script is told, see "ready"
        return addNode(graph, output, scene);
    };
    const sceneInput = (scene, i) => {
        if (!scene.inputs[i]) {
            const input = scene.output.context.createGain();
            input.channelCount = 1;  // mixed down to mono
            input.channelCountMode = "explicit";
            if (scene.node) input.connect(scene.node, 0, i);
            scene.inputs[i] = input;
        }
        return scene.inputs[i];
    };
    // Sends what a script has set in one go, and the next batch only when the
    // worklet has taken that one. Of a property that is set again meanwhile, only
    // the last value counts, so nothing piles up while the audio is suspended.
    const sendSettings = (scene) => {
        if (scene.busy || !scene.pending.size) return;
        scene.busy = true;
        queueMicrotask(() => {
            scene.node.port.postMessage([...scene.pending.values()]);
            scene.pending.clear();
        });
    };
    // The same checks as native, which reports errors at once.
    const valueCounts = {
        create: 0, destroy: 0, listenerPosition: 3, listenerOrientation: 6, room: 16, position: 3, orientation: 6,
        gain: 1, distance: 3, directivity: 2, width: 1, occlusion: 1, nearField: 1, roomGain: 1,
    };
    const setScene = (scene, key, source, numbers) => {
        const values = Array.from(numbers, Math.fround);
        if (values.length !== valueCounts[key] || !values.every(Number.isFinite)) return;
        const {used, pending} = scene;
        const forget = () => {
            for (const id of pending.keys()) if (id.endsWith(":" + source)) pending.delete(id);
        };
        if (key === "create") {
            source = 0;
            while (used[source]) source++;
            if (source >= scene.maxSources) return -1;
            used[source] = true;
            forget();
        } else if (key === "room") {
            if (values.slice(6, 12).some((material) => material < 0 || material > 23)) return;
        } else if (!key.startsWith("listener")) {
            if (!used[source]) throw Error("No such source");
            if (key === "destroy") {
                used[source] = false;
                forget();
                return 1;
            }
            if (key === "distance") {
                const [rolloff, min, max] = values;
                if (rolloff < 0 || rolloff > 2) return;
                if (min < 0 || max <= min) throw Error("Expected 0 <= minDistance < maxDistance");
            }
        }
        const id = key + (key === "room" || key.startsWith("listener") ? "" : ":" + source);
        pending.delete(id);
        pending.set(id, [key, source, values]);
        sendSettings(scene);
        return key === "create" ? source : 1;
    };

    const createWorklet = (graph, key, channels) => {
        const {name, options} = JSON.parse(key);
        const node = new AudioWorkletNode(graph.context, name,
            {...options, numberOfOutputs: 1, outputChannelCount: [channels]});
        const state = {messages: [], buffers: [], error: ""};
        node.port.onmessage = ({data}) => {
            if (state.messages.length >= 512) return;  // like the native queue
            const buffers = [];
            const json = JSON.stringify(data, (_, v) => {
                if (v instanceof ArrayBuffer) return {__pcm: buffers.push(v) - 1};
                if (ArrayBuffer.isView(v)) return Array.from(v);
                return v;
            });
            state.messages.push([json === undefined ? "null" : json, buffers.length]);
            state.buffers.push(...buffers);
        };
        node.onprocessorerror = () => { state.error = "The audio processor " + name + " failed"; };
        return addNode(graph, node, state);
    };

    const create = (graph, kind) => {
        const context = graph.context;
        switch (kind) {
            case "oscillator": return addNode(graph, context.createOscillator());
            case "gain": return addNode(graph, context.createGain());
            case "compressor": return addNode(graph, context.createDynamicsCompressor());
            case "panner": return addNode(graph, context.createStereoPanner());
            case "filter": return addNode(graph, context.createBiquadFilter());
            case "buffer": return addNode(graph, context.createBufferSource(), {ended: false});
            case "analyser": return addNode(graph, context.createAnalyser());
        }
    };

    const oscillatorTypes = {1: "sine", 3: "square", 4: "sawtooth", 6: "triangle"};
    const filterTypes = ["lowpass", "highpass", "bandpass", "lowshelf", "highshelf", "peaking", "notch", "allpass"];

    // Runs an operation on a graph. Returns undefined for an invalid one.
    const run = (graph, op, id, key, value, time, extra, data) => {
        const context = graph.context;
        if (![value, time, extra].every(Number.isFinite) || time < 0) return;
        switch (op) {
            case "resume":
                graph.wanted = true;
                context.resume().catch(() => {});
                return 1;
            case "suspend":
                graph.wanted = false;
                context.suspend().catch(() => {});
                return 1;
            case "time": return context.currentTime;
            case "module": return track(graph.owner, addModule(context, key).then(() => ({})));
            case "resonance": return createScene(graph, key, value, extra);
            case "create": return create(graph, key);
            case "worklet": return createWorklet(graph, key, value);
            case "mic": {
                const microphone = microphones.get(value);
                return microphone && addNode(graph, context.createMediaStreamSource(microphone.stream));
            }
        }
        const node = graph.nodes[id];
        const state = graph.state.get(node);
        if (!node) return;
        switch (op) {
            case "post": {
                const message = JSON.parse(key);
                if (message.param !== undefined) node.parameters.get(message.param).value = message.value;
                else node.port.postMessage(message.data);
                return 1;
            }
            case "poll": {
                const {messages, buffers, error} = state;
                state.messages = [];
                state.buffers = [];
                state.error = "";
                return {text: JSON.stringify({messages, error}), buffers};
            }
            case "ready": return track(graph.owner, state.ready);
            case "scene": return setScene(state, key, value, new Float64Array(data[0]));
            case "ended": return state && state.ended ? 1 : 0;
            case "connect":
            case "disconnect": {
                const target = graph.nodes[value];
                const scene = graph.state.get(target);
                const dest = key && target ? target[key]
                    : scene && scene.inputs ? extra < scene.maxSources && sceneInput(scene, extra) : target;
                if (!dest || target === node) return;
                node[op](dest);
                return 1;
            }
            case "type": {
                const type = node instanceof OscillatorNode ? oscillatorTypes[value] : filterTypes[value - 1];
                if (!type) return;
                node.type = type;
                return 1;
            }
            case "start": {
                if (!(node instanceof AudioBufferSourceNode)) {
                    node.start(time);
                    return 1;
                }
                if (!data.length || !data[0].byteLength || value < 0 || extra <= 0) return;
                const buffer = context.createBuffer(data.length, data[0].byteLength / 4, extra);
                data.forEach((bytes, i) => buffer.copyToChannel(new Float32Array(bytes), i));
                node.buffer = buffer;
                node.loop = key === "loop";
                // The node stays in the table. Let go of its samples once they have played.
                node.onended = () => {
                    state.ended = true;
                    node.buffer = null;
                };
                node.start(time, value);
                return 1;
            }
            case "stop":
                node.stop(time);
                return 1;
            case "analyse": {
                if (key in node) {
                    node[key] = value;
                    return 1;
                }
                const floats = key.startsWith("float");
                const samples = key.endsWith("Time");
                const out = new (floats ? Float32Array : Uint8Array)(samples ? node.fftSize : node.frequencyBinCount);
                node["get" + (floats ? "Float" : "Byte") + (samples ? "TimeDomain" : "Frequency") + "Data"](out);
                return out.buffer;
            }
        }
        const param = node[key];
        if (op === "read" && typeof param === "number") return param;  // reduction
        if (!(param instanceof AudioParam)) return;
        switch (op) {
            case "read": return param.value;
            case "write": param.value = value; return 1;
            case "set": param.setValueAtTime(value, time); return 1;
            case "linear": param.linearRampToValueAtTime(value, time); return 1;
            case "exponential":
                if (value <= 0) return;
                param.exponentialRampToValueAtTime(value, time);
                return 1;
            case "target":
                if (extra <= 0) return;
                param.setTargetAtTime(value, time, extra);
                return 1;
            case "cancel": param.cancelScheduledValues(time); return 1;
        }
    };

    // Operations that belong to a script context and not to a graph
    const host = (owner, op, id, key, data) => {
        switch (op) {
            case "open": owners.add(owner); return 1;
            case "release":
                owners.delete(owner);
                for (const [mic, {owner: of, stream}] of microphones) {
                    if (of !== owner) continue;
                    stream.getTracks().forEach((t) => t.stop());
                    microphones.delete(mic);
                }
                for (const [token, request] of requests) {
                    if (request.owner === owner) requests.delete(token);
                }
                return 1;
            case "createGraph": return createGraph(owner);
            case "result": {
                if (!requests.has(id)) return {text: JSON.stringify({error: "Unknown request"}), buffers: []};
                const {result} = requests.get(id);
                if (!result) return;
                requests.delete(id);
                const {error, text, buffers} = result;
                return {text: JSON.stringify({error, text}), buffers: buffers || []};
            }
            case "decode":
                return track(owner, new OfflineAudioContext(1, 1, rate).decodeAudioData(data[0]).then((pcm) => {
                    if (pcm.numberOfChannels > 2) throw Error("Expected mono or stereo audio");
                    const buffers = [];
                    for (let i = 0; i < pcm.numberOfChannels; i++) buffers.push(pcm.getChannelData(i).slice().buffer);
                    return {buffers};
                }));
            case "devices":
                return track(owner, (async () => {
                    const devices = await navigator.mediaDevices.enumerateDevices();
                    const inputs = devices.filter((d) => d.kind === "audioinput")
                        .map(({kind, deviceId, label}) => ({kind, deviceId, label: label || "Microphone"}));
                    return {text: JSON.stringify(inputs)};
                })());
            case "openMicrophone":
                return track(owner, (async () => {
                    const audio = key ? {deviceId: {exact: key}} : true;
                    const stream = await navigator.mediaDevices.getUserMedia({audio});
                    if (!owners.has(owner)) {
                        stream.getTracks().forEach((t) => t.stop());
                        throw Error("The script has ended");
                    }
                    const mic = next++;
                    microphones.set(mic, {owner, stream});
                    return {text: String(mic)};
                })());
            case "closeMicrophone": {
                const microphone = microphones.get(id);
                if (microphone) microphone.stream.getTracks().forEach((t) => t.stop());
                microphones.delete(id);
                return 1;
            }
        }
    };

    const audio = Module.mgfxAudio = {number: 0, text: "", buffers: []};
    audio.request = (graph, owner, op, id, key, value, time, extra, data) => {
        audio.buffers = [];
        let result;
        try {
            if (graph && op === "close") {
                closeGraph(graph);
                result = 1;
            } else if (graph) {
                const target = graphs.get(graph);
                if (target) result = run(target, op, id, key, value, time, extra, data);
            } else {
                result = host(owner, op, id, key, data);
            }
        } catch (e) {
            audio.text = String(e && e.message || e);
            return TEXT;
        }
        if (result === undefined) return UNDEFINED;
        if (typeof result === "number") {
            audio.number = result;
            return NUMBER;
        }
        if (result instanceof ArrayBuffer) {
            audio.buffers = [result];
            return BUFFER;
        }
        audio.text = result.text;
        audio.buffers = result.buffers;
        return TEXT_AND_BUFFERS;
    };
});

// data: `count` blocks of `size` bytes
EM_JS(int, mgfxAudioRequest, (int graph, int owner, const char* op, double id, const char* key, double value,
                              double time, double extra, const void* const* data, int count, int size), {
    const blocks = [];
    for (let i = 0; i < count; i++) {
        const start = HEAPU32[(data >> 2) + i];
        blocks.push(HEAPU8.slice(start, start + size).buffer);
    }
    return Module.mgfxAudio.request(graph, owner, UTF8ToString(op), id, UTF8ToString(key), value, time, extra, blocks);
});
EM_JS(double, mgfxAudioNumber, (), { return Module.mgfxAudio.number; });
EM_JS(char*, mgfxAudioText, (), { return stringToNewUTF8(Module.mgfxAudio.text); });
EM_JS(int, mgfxAudioBufferCount, (), { return Module.mgfxAudio.buffers.length; });
EM_JS(int, mgfxAudioBufferSize, (int index), { return Module.mgfxAudio.buffers[index].byteLength; });
EM_JS(void, mgfxAudioBufferCopy, (int index, void* out), {
    HEAPU8.set(new Uint8Array(Module.mgfxAudio.buffers[index]), out);
});

Value takeBuffer(jsengine::Context& c, int index) {
    std::vector<uint8_t> bytes(static_cast<size_t>(mgfxAudioBufferSize(index)));
    mgfxAudioBufferCopy(index, bytes.data());
    return c.newArrayBuffer(bytes.data(), bytes.size());
}

// The script's arguments: (operation, id, key, value, time, constant, ...buffers),
// with numbers in place of the buffers for "scene".
// Text alone is an error message; the classes throw it.
Value request(jsengine::Context& c, int graph, int owner, Args args) {
    auto number = [&](size_t i) { return i < args.size() ? args[i].toNumber() : 0.0; };
    const std::string op = args.empty() ? "" : args[0].toString();
    const std::string key = args.size() > 2 ? args[2].toString() : "";
    std::vector<const void*> data;
    size_t size = 0;
    std::vector<double> values;
    if (op == "scene") {  // these are numbers
        for (size_t i = 6; i < args.size(); ++i) values.push_back(args[i].toNumber());
        size = values.size() * sizeof(double);
        data.push_back(values.data());
    }
    for (size_t i = 6; i < args.size() && op != "scene"; ++i) {
        size_t bytes = 0;
        const void* block = args[i].getArrayBufferData(&bytes);
        if (!block || (i > 6 && bytes != size)) return c.undefined();
        size = bytes;
        data.push_back(block);
    }
    switch (mgfxAudioRequest(graph, owner, op.c_str(), number(1), key.c_str(), number(3), number(4), number(5),
                             data.data(), static_cast<int>(data.size()), static_cast<int>(size))) {
        case Number: return c.number(mgfxAudioNumber());
        case Buffer: return takeBuffer(c, 0);
        case Text:
        case TextAndBuffers: {
            std::unique_ptr<char, decltype(&std::free)> text(mgfxAudioText(), std::free);
            const int count = mgfxAudioBufferCount();
            if (!count && op != "poll" && op != "result") return c.string(text.get());
            auto result = c.array();
            result.setProperty(0u, c.string(text.get()));
            for (int i = 0; i < count; ++i) result.setProperty(static_cast<uint32_t>(i + 1), takeBuffer(c, i));
            return result;
        }
        default: return c.undefined();
    }
}

void simpleRequest(int graph, int owner, const char* op) {
    mgfxAudioRequest(graph, owner, op, 0, "", 0, 0, 0, nullptr, 0, 0);
}

// Closes the browser's context when the script does, or when the script ends.
struct Graph {
    int id;
    ~Graph() { simpleRequest(id, 0, "close"); }
};

// Stops the script's microphones when it ends.
struct Owner {
    int id;
    explicit Owner(int value) : id(value) { simpleRequest(0, id, "open"); }
    ~Owner() { simpleRequest(0, id, "release"); }
};
} // namespace

void registerWebAudioBindings(jsengine::Context& ctx) {
    mgfxAudioInstall();
    static int nextOwner = 1;
    auto owner = std::make_shared<Owner>(nextOwner++);

    ctx.setGlobal("_inspectWorklet", ctx.function("_inspectWorklet", [](jsengine::Context& c, Value, Args args) {
        if (args.empty()) return c.undefined();
        auto engine = jsengine::createEngine();
        auto probe = engine->createContext();
        auto result = probe->eval(args[0].toString(), "worklet-registration.js");
        if (probe->hasException()) return c.string(probe->getExceptionMessage());
        return c.string(result.toString());
    }));
    ctx.setGlobal("_audioRequest", ctx.function("_audioRequest", [owner](jsengine::Context& c, Value, Args args) {
        return request(c, 0, owner->id, args);
    }));
    ctx.setGlobal("_createAudioGraph", ctx.function("_createAudioGraph", [owner](jsengine::Context& c, Value, Args) {
        const int kind = mgfxAudioRequest(0, owner->id, "createGraph", 0, "", 0, 0, 0, nullptr, 0, 0);
        if (kind != Number) return c.undefined();
        auto graph = std::make_shared<Graph>(static_cast<int>(mgfxAudioNumber()));
        return c.function("audioGraph", [graph](jsengine::Context& js, Value, Args args) mutable {
            if (!graph || args.empty()) return js.undefined();
            if (args[0].toString() == "close") {
                graph.reset();
                return js.number(1);
            }
            return request(js, graph->id, 0, args);
        });
    }));

    // The browser answers some requests with a promise, which cannot cross into
    // the script's engine: ask for the result until it is there.
    ctx.eval(R"JS(
(() => {
const request = globalThis._audioRequest;
const createGraph = globalThis._createAudioGraph;
delete globalThis._audioRequest;
const wait = token => new Promise((resolve, reject) => {
    if (typeof token !== 'number') return reject(Error(token || 'Web Audio request failed'));
    const poll = () => {
        const result = request('result', token);
        if (result === undefined) return setTimeout(poll, 5);
        const {error, text} = JSON.parse(result[0]);
        if (error) reject(Error(error));
        else resolve({text, buffers: result.slice(1)});
    };
    poll();
});
globalThis._browserAudio = {wait};
globalThis._decodeAudio = async data => (await wait(request('decode', 0, '', 0, 0, 0, data))).buffers;
globalThis._audioInput = (id, stop) => {
    if (id === undefined) return wait(request('devices')).then(r => JSON.parse(r.text));
    if (stop) return request('closeMicrophone', id);
    return wait(request('openMicrophone', 0, id ? String(id) : '')).then(r => Number(r.text));
};
globalThis._createAudioGraph = () => {
    const graph = createGraph();
    if (!graph) throw Error('This browser cannot create an AudioContext');
    return (op, ...args) => {
        const result = graph(op, ...args);
        if (op !== 'poll' || !Array.isArray(result)) return result;
        const {messages, error} = JSON.parse(result[0]);
        let next = 1;
        const list = messages.map(([json, count]) => [json, ...result.slice(next, next += count)]);
        if (error) list.error = error;
        return list;
    };
};
})();
)JS", "web-audio-browser");
    ctx.eval(webAudioApi, "web-audio");
}
} // namespace mgfx
