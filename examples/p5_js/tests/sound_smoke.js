// Run via p5.py --test-sound with SDL's dummy playback device.
let tone, spectrum, audio, step = 0, deadline = 0;

function setup() {
    createCanvas(160, 90);
    audio = getAudioContext();
    spectrum = new p5.FFT(0, 1024);
    tone = new p5.Oscillator('sine');
    tone.freq(440);
    tone.amp(0.1);
    tone.start();
    userStartAudio().catch(console.error);
}

function draw() {
    if (step > 3 || audio.currentTime < deadline + 0.18) return;
    deadline = audio.currentTime;
    const wave = spectrum.waveform(1024, 'float');
    const bins = spectrum.analyze();
    const peak = Math.max(...wave.map(Math.abs));
    const hz = bins.indexOf(Math.max(...bins)) * audio.sampleRate / (2 * bins.length);
    console.log('Audio measurement', step, hz, peak);
    const expected = [440, 880, 0, 375][step++];
    if (expected ? !(peak > 0.01 && peak < 0.25 && Math.abs(hz - expected) < 25) : !(peak < 0.001))
        throw Error('Unexpected signal for ' + expected + ' Hz');
    if (step === 1) {
        tone.freq(880, 0.04);
    } else if (step === 2) {
        tone.amp(0, 0.02);
    } else if (step === 3) {
        tone.stop();
        const source = audio.createBufferSource();
        source.buffer = audio.createBuffer(1, 128, audio.sampleRate);
        const channel = source.buffer.getChannelData(0);
        for (let i = 0; i < channel.length; ++i) channel[i] = 0.08 * Math.sin(TWO_PI * i / 128);
        source.loop = true;
        source.connect(p5.soundOut.input);
        source.start();
    } else {
        audio.suspend().then(() => {
            if (audio.state !== 'suspended') throw Error('Failed to suspend');
            return audio.resume();
        }).then(() => audio.close()).then(() => {
            if (audio.state === 'closed') console.log('P5 SOUND PASS');
        }).catch(console.error);
    }
}
