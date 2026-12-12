// Small Web Audio surface shared by both probes. All calls run on the
// control thread before playback. The audio callback never enters QuickJS.
class AudioParam {
    constructor(node) { this.node = node; }
    set value(value) { this.setValueAtTime(value, 0); }
    setValueAtTime(value, when) {
        param(this.node, value, when, false);
        return this;
    }
    linearRampToValueAtTime(value, when) {
        param(this.node, value, when, true);
        return this;
    }
}

class AudioNode {
    constructor(id) { this.id = id; }
    connect(destination) {
        if (!(destination instanceof AudioNode) || destination instanceof OscillatorNode ||
            this === destination || !this.id) throw new TypeError('Invalid connection');
        connect(this.id, destination.id);
        return destination;
    }
}

class OscillatorNode extends AudioNode {
    constructor() {
        super(node(true));
        this.frequency = new AudioParam(this.id);
    }
    get type() { return 'sine'; }
    set type(type) {
        if (type !== 'sine') throw new TypeError('Only sine is implemented');
    }
    start(when = 0) { schedule(this.id, when, true); }
    stop(when = 0) { schedule(this.id, when, false); }
}

class GainNode extends AudioNode {
    constructor() {
        super(node(false));
        this.gain = new AudioParam(this.id);
    }
}

class AudioContext {
    constructor() {
        if (AudioContext.active) throw new Error('Only one context per probe');
        AudioContext.active = true;
        this.destination = new AudioNode(0);
        this.sampleRate = 48000;
        this.currentTime = 0;
    }
    createOscillator() { return new OscillatorNode(); }
    createGain() { return new GainNode(); }
}
