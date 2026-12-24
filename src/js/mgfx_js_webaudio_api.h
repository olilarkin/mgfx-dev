#pragma once

// The Web Audio classes scripts see, in JavaScript. They sit on four host
// functions, which LabSound (mgfx_js_webaudio.cpp) or the browser's own Web
// Audio (mgfx_js_webaudio_web.cpp) provides: _createAudioGraph, _decodeAudio,
// _audioInput and _inspectWorklet.
namespace mgfx {
inline constexpr char webAudioApi[] = R"JS(
(() => {
const createGraph = globalThis._createAudioGraph;
delete globalThis._createAudioGraph;
// Set where the browser's own Web Audio renders the graph.
const browserAudio = globalThis._browserAudio;
delete globalThis._browserAudio;

class AudioParam {
    constructor(node, name) {
        this._node = node;
        this._name = name;
        this.defaultValue = this.value;
    }
    _apply(op, value, time, constant) {
        this._node._call(op, this._name, value, time, constant);
        return this;
    }
    get value() { return this._node._call('read', this._name); }
    set value(v) { this._apply('write', v); }
    setValueAtTime(v,t) { return this._apply('set',v,t); }
    linearRampToValueAtTime(v,t) { return this._apply('linear',v,t); }
    exponentialRampToValueAtTime(v,t) { return this._apply('exponential',v,t); }
    setTargetAtTime(v,t,k) { return this._apply('target',v,t,k); }
    cancelScheduledValues(t) { return this._apply('cancel',0,t); }
}

class AudioNode {
    constructor(context, kind, params = []) {
        this.context = context;
        this._id = kind ? context._call('create',0,kind) : 0;
        this._outputs = new Set();
        this.channelCount = 2;
        this.numberOfInputs = kind === 'oscillator' || kind === 'buffer' ? 0 : 1;
        this.numberOfOutputs = kind ? 1 : 0;
        for (const name of params) this[name] = new AudioParam(this, name);
    }
    _call(op,...args) { return this.context._call(op,this._id,...args); }
    _route(op,dest) {
        const node = dest instanceof AudioParam ? dest._node : dest;
        if (!(node instanceof AudioNode) || node.context !== this.context)
            throw TypeError('Expected a node or parameter in the same AudioContext');
        this._call(op,dest instanceof AudioParam ? dest._name : '',node._id);
    }
    connect(dest, output = 0, input = 0) {
        if (input || output) throw RangeError('Only port 0 is supported');
        if (!this._outputs.has(dest)) {
            this._route('connect',dest);
            this._outputs.add(dest);
        }
        if (!(dest instanceof AudioParam)) return dest;
    }
    disconnect(dest) {
        for (const target of this._outputs) {
            if (dest === undefined || dest === 0 || dest === target) {
                this._route('disconnect',target);
                this._outputs.delete(target);
            }
        }
    }
}

class OscillatorNode extends AudioNode {
    constructor(ctx) {
        super(ctx,'oscillator',['frequency','detune']);
        this.type = 'sine';
    }
    get type() { return this._type; }
    set type(type) {
        this._call('type','',Number(({sine:1,square:3,sawtooth:4,triangle:6})[type]));
        this._type = type;
    }
    start(t = 0) {
        if (this._started) throw Error('Oscillator already started');
        this._call('start','',0,t);
        this._started = true;
    }
    stop(t = 0) { this._call('stop','',0,t); }
}
class GainNode extends AudioNode {
    constructor(ctx) { super(ctx,'gain',['gain']); }
}
class StereoPannerNode extends AudioNode {
    constructor(ctx) { super(ctx,'panner',['pan']); this.pan.value = 0; }
}
class DynamicsCompressorNode extends AudioNode {
    constructor(ctx) { super(ctx,'compressor',['threshold','knee','ratio','attack','release']); }
    get reduction() { return this._call('read','reduction'); }
}
class BiquadFilterNode extends AudioNode {
    constructor(ctx) { super(ctx,'filter',['frequency','Q','gain','detune']); this.type = 'lowpass'; }
    get type() { return this._type; }
    set type(type) {
        const types = ['lowpass','highpass','bandpass','lowshelf','highshelf','peaking','notch','allpass'];
        this._call('type','',types.indexOf(type)+1);
        this._type = type;
    }
}
class AudioBuffer {
    constructor({numberOfChannels = 1,length,sampleRate}) {
        if (![1,2].includes(numberOfChannels) || !(length >= 1) || !(sampleRate > 0))
            throw RangeError('Expected mono or stereo audio');
        this._data = Array.from({length:numberOfChannels}, () => new Float32Array(length));
        this.numberOfChannels = numberOfChannels;
        this.sampleRate = sampleRate;
        this.length = this._data[0].length;
        this.duration = this.length / sampleRate;
    }
    getChannelData(i) { return this._data[i]; }
}
class AudioBufferSourceNode extends AudioNode {
    constructor(ctx) {
        super(ctx,'buffer',['playbackRate','detune']);
        this.buffer = null;
        this._listeners = new Set();
        this.loop = false;
    }
    start(t = 0,offset = 0,duration) {
        if (this._started) throw Error('Source already started');
        if (this.buffer) {
            this._call('start',this.loop ? 'loop' : '',offset,t,this.buffer.sampleRate,
                       ...this.buffer._data.map(a => a.buffer));
            this.context._watch(this);
            if (duration !== undefined) this.stop(Math.max(t,this.context.currentTime)+duration);
        }
        this._started = true;
    }
    addEventListener(type,fn) { if (type === 'ended') this._listeners.add(fn); }
    removeEventListener(type,fn) { if (type === 'ended') this._listeners.delete(fn); }
    _poll() {
        if (!this._call('ended')) return;
        this.context._ports.delete(this);
        const event = {type:'ended',target:this};
        this.onended?.(event);
        for (const fn of this._listeners) fn(event);
    }
    stop(t = 0) { this._call('stop','',0,t); }
}
class AnalyserNode extends AudioNode {
    constructor(ctx) {
        super(ctx,'analyser');
        for (const [key,initial] of Object.entries({fftSize:2048,minDecibels:-100,maxDecibels:-30,smoothingTimeConstant:0.8})) {
            let value = initial;
            Object.defineProperty(this,key,{
                get: () => value,
                set: v => { this._call('analyse',key,v); value = v; }
            });
        }
    }
    get frequencyBinCount() { return this.fftSize/2; }
    _copy(out,key,Type,count) {
        const data = new Type(this._call('analyse',key));
        out.set(data.subarray(0,Math.min(out.length,count)));
    }
    getByteFrequencyData(a) { this._copy(a,'byteFreq',Uint8Array,this.frequencyBinCount); }
    getFloatFrequencyData(a) { this._copy(a,'floatFreq',Float32Array,this.frequencyBinCount); }
    getByteTimeDomainData(a) { this._copy(a,'byteTime',Uint8Array,this.fftSize); }
    getFloatTimeDomainData(a) { this._copy(a,'floatTime',Float32Array,this.fftSize); }
}

)JS" R"JS(

// Worklet modules use a separate JS realm on the audio worker. Pass source
// and plain options across the boundary, never functions from the UI engine.
const workletPrelude = `
globalThis.sampleRate = 48000;
globalThis.currentTime = 0;
globalThis.currentFrame = 0;
const processors = new Map();
function registerProcessor(name, ctor) {
    if (processors.has(name)) throw Error('Duplicate audio processor ' + name);
    if (typeof ctor.prototype.process !== 'function') throw TypeError('Expected process()');
    processors.set(name, ctor);
}
function AudioWorkletProcessor() {
    this.port = {
        postMessage(data) {
            const buffers = [];
            const json = JSON.stringify(data, (_,v) => {
                if (v instanceof ArrayBuffer) return {__pcm:buffers.push(v)-1};
                if (ArrayBuffer.isView(v)) return Array.from(v);
                return v;
            });
            _send(json, ...buffers);
        }
    };
}
function setupProcessor(name, options) {
    const Ctor = processors.get(name);
    const processor = new Ctor(options);
    const params = {};
    for (const desc of Ctor.parameterDescriptors || [])
        params[desc.name] = new Float32Array([options.parameterData?.[desc.name] ?? desc.defaultValue ?? 0]);
    // p5's recorder and amplitude processors request stereo even for a mono source.
    const stereo = options.processorOptions?.numInputChannels === 2;
    let ctl, inPool, outPool, inputList, outputList, length = -1, connected = -1, duplicate = false;
    // The host reads and writes PCM and control values in _io directly, so a
    // quantum allocates nothing here unless the channel layout changes.
    globalThis._bind = (channels, frames, maxInputs) => {
        const io = new ArrayBuffer(64 + (maxInputs + 1 + channels) * frames * 4);
        const view = i => new Float32Array(io, 64 + i * frames * 4, frames);
        ctl = new Float64Array(io, 0, 8);
        inPool = Array.from({length:maxInputs + 1}, (_, i) => view(i));
        outPool = Array.from({length:channels}, (_, i) => view(maxInputs + 1 + i));
        globalThis._io = io;
    };
    function layout(count, inputs) {
        length = count;
        connected = inputs;
        outputList = [outPool.map(a => a.subarray(0, count))];
        duplicate = inputs === 1 && stereo && options.numberOfInputs !== 0;
        const channels = inPool.slice(0, inputs).map(a => a.subarray(0, count));
        if (duplicate) channels.push(inPool[inPool.length - 1].subarray(0, count));
        inputList = options.numberOfInputs === 0 ? [] : [channels];
    }
    globalThis._deliver = messages => {
        for (let i = 0; i < messages.length; i++) {
            const event = JSON.parse(messages[i]);
            if (event.param !== undefined) params[event.param][0] = event.value;
            else processor.port.onmessage?.(event);
        }
    };
    globalThis._render = () => {
        globalThis.currentTime = ctl[0];
        globalThis.currentFrame = Math.round(ctl[0] * sampleRate);
        if (ctl[3] !== length || ctl[1] !== connected) layout(ctl[3], ctl[1]);
        const output = outputList[0];
        for (let i = 0; i < output.length; i++) output[i].fill(0);
        if (duplicate) inputList[0][1].set(inputList[0][0]);
        ctl[2] = processor.process(inputList, outputList, params) ? 1 : 0;
    };
}
`;
class AudioWorklet {
    constructor(context) {
        this._context = context;
        this._modules = new Map();
    }
    async addModule(url) {
        const response = await fetch(url);
        if (!response.ok) throw Error('Cannot load worklet ' + url);
        const source = await response.text();
        const code = workletPrelude + '\n{\n' + source + '\n}\n';
        const metadata = _inspectWorklet(code +
            'JSON.stringify([...processors].map(([name,Ctor]) => [name,Ctor.parameterDescriptors || []]))');
        if (!metadata.startsWith('[')) throw Error(metadata);
        if (browserAudio) await browserAudio.wait(this._context._call('module',0,source));
        for (const [name,params] of JSON.parse(metadata)) {
            if (this._modules.has(name)) throw Error('Duplicate audio processor ' + name);
            this._modules.set(name,{code,params});
        }
    }
}
class AudioWorkletNode extends AudioNode {
    constructor(ctx,name,options = {}) {
        const module = ctx.audioWorklet._modules.get(name);
        if (!module) throw Error('Unregistered audio processor ' + name);
        if ((options.numberOfInputs ?? 1) > 1 || (options.numberOfOutputs ?? 1) !== 1)
            throw RangeError('Expected at most one input and one output');
        super(ctx);
        const code = browserAudio ? JSON.stringify({name,options}) :
            module.code + 'setupProcessor(' + JSON.stringify(name) + ',' + JSON.stringify(options) + ');';
        this._id = ctx._call('worklet',0,code,options.outputChannelCount?.[0] ?? 2);
        this.numberOfInputs = options.numberOfInputs ?? 1;
        this.numberOfOutputs = 1;
        this.parameters = new Map();
        for (const desc of module.params) {
            let value = options.parameterData?.[desc.name] ?? desc.defaultValue ?? 0;
            const node = this;
            this.parameters.set(desc.name, {
                ...desc,
                get value() { return value; },
                set value(v) {
                    if (!Number.isFinite(v)) throw TypeError('Expected finite parameter');
                    node._call('post',JSON.stringify({param:desc.name,value:v}));
                    value = v;
                }
            });
        }
        this.port = {
            postMessage: data => this._call('post',JSON.stringify({data})),
            close: () => ctx._ports.delete(this)
        };
        ctx._watch(this);
    }
    _poll() {
        const messages = this._call('poll');
        if (messages.error) {
            this.port.close();
            if (this.onprocessorerror) this.onprocessorerror({message:messages.error});
            else console.error('AudioWorklet',messages.error);
        }
        for (const [json,...buffers] of messages) {
            const data = JSON.parse(json,(_,v) => Number.isInteger(v?.__pcm) ? buffers[v.__pcm] : v);
            this.port.onmessage?.({data});
        }
    }
}

class MediaStreamTrack {
    constructor(id) {
        this.kind = 'audio';
        this.readyState = 'live';
        this._id = id;
    }
    stop() {
        if (this.readyState === 'live') _audioInput(this._id,true);
        this.readyState = 'ended';
    }
}
class MediaStream {
    constructor(track) { this._track = track; }
    get active() { return this._track.readyState === 'live'; }
    getTracks() { return [this._track]; }
    getAudioTracks() { return this.getTracks(); }
}
navigator.mediaDevices = {
    ...navigator.mediaDevices,
    async enumerateDevices() { return await _audioInput(); },
    async getUserMedia({audio,video} = {}) {
        if (!audio || video) throw Error('Only audio input is available');
        const device = audio.deviceId?.exact ?? audio.deviceId;
        const id = await _audioInput(!device || device === 'default' ? 0 : browserAudio ? device : Number(device));
        if (typeof id !== 'number') throw Error(id || 'Invalid audio device');
        return new MediaStream(new MediaStreamTrack(id));
    }
};
class MediaStreamAudioSourceNode extends AudioNode {
    constructor(ctx,{mediaStream}) {
        if (!mediaStream.active) throw Error('Microphone is stopped');
        super(ctx);
        this.mediaStream = mediaStream;
        this.numberOfInputs = 0;
        this.numberOfOutputs = 1;
        this._id = ctx._call('mic',0,'',mediaStream.getAudioTracks()[0]._id);
    }
}

class AudioContext {
    constructor() {
        this._graph = createGraph();
        this.sampleRate = 48000;
        this.state = 'suspended';
        this.destination = new AudioNode(this);
        this.audioWorklet = new AudioWorklet(this);
        this._ports = new Set();
    }
    _call(op,id = 0,key = '',v = 0,t = 0,k = 0,...buffers) {
        const result = this._graph(op,id,key,+v,+t,+k,...buffers);
        if (typeof result === 'string') throw Error(result);
        if (result === undefined) throw Error('Web Audio: invalid ' + op + ' ' + key);
        return result;
    }
    get currentTime() { return this.state === 'closed' ? this._end : this._call('time'); }
    async resume() { this._call('resume'); this.state = 'running'; }
    async suspend() { this._call('suspend'); this.state = 'suspended'; }
    async close() { this._end = this.currentTime; this._call('close'); this.state = 'closed'; this._ports.clear(); }
    _watch(node) {
        this._ports.add(node);
        if (this._timer === undefined) this._timer = setInterval(() => {
            if (this.state === 'closed' || !this._ports.size) {
                clearInterval(this._timer);
                this._timer = undefined;
                return;
            }
            for (const port of this._ports) port._poll();
        }, 10);
    }
    createMediaStreamSource(mediaStream) { return new MediaStreamAudioSourceNode(this,{mediaStream}); }
    decodeAudioData(data,success,failure) {
        const promise = Promise.resolve().then(async () => {
            const channels = await _decodeAudio(data);
            if (!channels?.length) throw Error('Invalid or unsupported audio data');
            const buffer = this.createBuffer(channels.length,channels[0].byteLength/4,this.sampleRate);
            channels.forEach((bytes,i) => buffer.getChannelData(i).set(new Float32Array(bytes)));
            return buffer;
        });
        if (success || failure) promise.then(success,failure);
        return promise;
    }
    createGain() { return new GainNode(this); }
    createOscillator() { return new OscillatorNode(this); }
    createStereoPanner() { return new StereoPannerNode(this); }
    createDynamicsCompressor() { return new DynamicsCompressorNode(this); }
    createBiquadFilter() { return new BiquadFilterNode(this); }
    createAnalyser() { return new AnalyserNode(this); }
    createBufferSource() { return new AudioBufferSourceNode(this); }
    createBuffer(numberOfChannels,length,sampleRate) { return new AudioBuffer({numberOfChannels,length,sampleRate}); }
}
const api = {MediaStream,MediaStreamTrack,MediaStreamAudioSourceNode,AudioWorkletNode,AudioContext,AudioNode,AudioParam,AudioBuffer,AudioBufferSourceNode,OscillatorNode,
             GainNode,StereoPannerNode,DynamicsCompressorNode,BiquadFilterNode,AnalyserNode};
Object.assign(globalThis,api);
Object.assign(window,api);
})();
)JS";
} // namespace mgfx
