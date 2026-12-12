// Run with js_canvas_demo --p5-sound. Hold and slide across the keys.
const notes = ['C', 'D', 'E', 'G', 'A', 'C', 'D', 'E', 'G', 'A'];
const steps = [0, 2, 4, 7, 9, 12, 14, 16, 19, 21];
const waves = ['sine', 'triangle', 'sawtooth', 'square'];
let voice, fft, note = -1, shape = 0, hz = 0, error = '';

function setup() {
    createCanvas(840, 420);
    textFont('monospace');
    voice = new p5.Oscillator(waves[shape]);
    voice.amp(0);
    voice.start();
    fft = new p5.FFT(0.65, 1024);
}

function play() {
    getAudioContext().resume().catch(e => { error = String(e); });
    const index = constrain(floor((mouseX - 30) / 78), 0, 9);
    if (index === note) return;
    note = index;
    hz = 130.8128 * pow(2, steps[note] / 12);
    voice.freq(hz, 0.025);
    voice.amp(0.09, 0.025);
}
function mousePressed() { play(); }
function mouseDragged() { play(); }
function mouseReleased() {
    voice.amp(0, 0.08);
    note = -1;
}
function keyPressed() {
    if (key === ' ') {
        shape = (shape + 1) % waves.length;
        voice.setType(waves[shape]);
        return false;
    }
}

function draw() {
    background('#101822');
    noStroke();
    fill('#e5f1ed');
    textSize(20);
    text('LABSOUND   /   ' + waves[shape].toUpperCase(), 30, 39);
    fill('#71edbf');
    text(note < 0 ? 'STANDBY' : nf(hz, 3, 1) + ' Hz', 695, 39);

    stroke('#233341');
    for (let x = 30; x <= 810; x += 39) line(x, 65, x, 245);
    for (let y = 65; y <= 245; y += 30) line(30, y, 810, y);
    const samples = fft.waveform(1024, 'float');
    noFill();
    stroke('#71edbf');
    strokeWeight(2);
    beginShape();
    for (let i = 0; i < samples.length; i += 2)
        vertex(30 + 780 * i / 1022, 155 - constrain(samples[i] * 880, -90, 90));
    endShape();
    strokeWeight(1);

    noStroke();
    textSize(18);
    for (let i = 0; i < notes.length; ++i) {
        const x = 30 + 78 * i;
        fill(i === note ? '#71edbf' : '#263644');
        rect(x, 270, 74, 84, 6);
        fill(i === note ? '#101822' : '#e5f1ed');
        text(notes[i] + (i < 5 ? '3' : '4'), x + 26, 320);
    }
    textSize(15);
    fill('#a9bfcd');
    text(error || 'Hold and drag to play     /     Space changes waveform', 30, 392);
}
