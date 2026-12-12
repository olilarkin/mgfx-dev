// The p5 host returns arrays for querySelectorAll().
globalThis.NodeList ??= Array;

// Tone.js r10 uses a Worker solely to post clock ticks. Run that clock on
// MGFX's event loop. LabSound's audio clock runs on a separate thread.
globalThis.Worker = class ToneClock {
    constructor(url) {
        this.listeners = [];
        this.interval = 30;
        fetch(url).then(r => r.text()).then(code => {
            const match = /var timeoutTime = ([\d.]+)/.exec(code);
            if (!match) throw Error('Only the p5.sound clock worker is supported');
            this.interval = Number(match[1]);
            this.tick();
        });
    }
    tick() {
        if (this.closed) return;
        this.timer = setTimeout(() => this.tick(),this.interval);
        for (const fn of this.listeners) fn({data:'tick'});
    }
    addEventListener(type,fn) { if (type === 'message') this.listeners.push(fn); }
    postMessage(ms) { this.interval = Number(ms); }
    terminate() { this.closed = true; clearTimeout(this.timer); }
};

// p5.sound uses instanceof to distinguish its legacy fallback from worklets.
globalThis.ScriptProcessorNode ??= class ScriptProcessorNode {};

const makeElement = document.createElement.bind(document);
document.createElement = function(tag,...args) {
    const element = makeElement(tag,...args);
    if (tag === 'audio') element.canPlayType = mime =>
        /^audio\/(wav|mpeg|ogg|flac)\b/i.test(mime) ? 'probably' : '';
    return element;
};
