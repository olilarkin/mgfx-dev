// p5.py supplies a 600 ms mono 440 Hz WAV at 24 kHz and SDL dummy devices.
let file, recording, recorder, meter, mic, audio, tap, analyser;
let captured = false, measured = false, recorded = false, ended = false;
let message = false, processed = false, finished = false;

function preload() {
    file = loadSound('tone.wav', undefined, e => console.error(e));
}

function setup() {
    createCanvas(160, 90);
    audio = getAudioContext();
    if (file.buffer.sampleRate !== 48000 || Math.abs(file.duration() - 0.6) > 0.001)
        throw Error('Unexpected decoded sample rate or duration');
    recording = new p5.SoundFile();
    recorder = new p5.SoundRecorder();
    meter = new p5.Amplitude();
    meter.setInput(file);
    mic = new p5.AudioIn();
    startTest().catch(e => console.error(e));
}

async function startTest() {
    const devices = await mic.getSources();
    if (!devices.length) throw Error('No dummy microphone');
    mic.setSource(0);
    await new Promise((resolve,reject) => mic.start(resolve,reject));

    // Exercise a sketch-defined processor as well as the bundled p5 processors.
    const url = URL.createObjectURL(new Blob([`
        globalThis.workletScopeMarker = true;
        class Attenuator extends AudioWorkletProcessor {
            static get parameterDescriptors() { return [{name:'level',defaultValue:0}]; }
            constructor() {
                super();
                this.port.onmessage = e => {
                    this.gain = e.data;
                    this.port.postMessage({gain:this.gain, rate:sampleRate});
                };
            }
            process(inputs, outputs, parameters) {
                const input = inputs[0][0];
                const output = outputs[0][0];
                if (input) for (let i = 0; i < output.length; ++i) output[i] = input[i] * parameters.level[0];
                return true;
            }
        }
        registerProcessor('attenuate', Attenuator);
    `], {type:'application/javascript'}));
    await audio.audioWorklet.addModule(url);
    URL.revokeObjectURL(url);
    tap = new AudioWorkletNode(audio, 'attenuate', {outputChannelCount:[1]});
    if (globalThis.workletScopeMarker) throw Error('Worklet leaked into sketch');
    tap.parameters.get('level').value = 0.25;
    tap.port.onmessage = e => { message = e.data.gain === 0.25 && e.data.rate === 48000; };
    tap.port.postMessage(0.25);
    analyser = audio.createAnalyser();
    file.connect(tap);
    tap.connect(analyser);
    file.onended(() => { ended = true; });
    recorder.record(recording, 0.3, () => {
        const samples = recording.buffer.getChannelData(0);
        const peak = Math.max(...samples.subarray(4000, 8000));
        console.log('Recorded seconds and peak', recording.duration(), peak);
        recorded = recording.duration() >= 0.29 && recording.duration() < 0.34 && peak > 0.02 && peak < 0.13;
    });
    file.play();
    await audio.resume();
}

function draw() {
    if (finished || audio.currentTime < 0.12) return;
    if (!captured && mic.stream) {
        const track = mic.stream.getAudioTracks()[0];
        if (track.readyState !== 'live') throw Error('Expected a live microphone');
        mic.stop();
        captured = track.readyState === 'ended';
    }
    const samples = new Float32Array(2048);
    analyser.getFloatTimeDomainData(samples);
    const peak = Math.max(...samples);
    if (peak > 0.01 && peak < 0.03) processed = true;
    if (meter.getLevel() > 0.01 && file.currentTime() > 0.08) measured = true;
    if (audio.currentTime < 0.8) return;
    finished = true;
    console.log('Capture, meter, recording, ended, message, DSP', captured, measured, recorded, ended, message, processed);
    if (captured && measured && recorded && ended && message && processed)
        console.log('P5 MEDIA PASS');
}
