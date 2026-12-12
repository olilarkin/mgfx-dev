// MGFX p5.js audition sketch. Both files are rendered by the native probes.
const tracks = [
    { label: 'LabSound', file: 'lab.wav', ink: '#69e1bd' },
    { label: 'web-audio-api-rs', file: 'rust.wav', ink: '#ffa674' }
];
let active = -1;
let started = 0;

function preload() {
    for (const track of tracks) {
        track.bytes = loadBytes(track.file);
        track.audio = Audio.load(track.file);
    }
}

function setup() {
    createCanvas(760, 420);
    pixelDensity(1);
    for (const track of tracks) {
        const bytes = track.bytes.bytes;
        const pcm = new DataView(bytes.buffer, bytes.byteOffset + 44);
        track.peaks = [];
        for (let x = 0; x < 640; x++) {
            let peak = 0;
            for (let i = 0; i < 150; i++)
                peak = max(peak, abs(pcm.getInt16(2 * (150 * x + i), true)));
            track.peaks.push(peak / 170);
        }
        if (!track.audio.isValid) throw Error('Cannot open ' + track.file);
    }
    console.log('Both 48 kHz renders ready');
    noLoop();
}

function draw() {
    const elapsed = millis() - started;
    if (elapsed >= 2000) active = -1;
    background('#10151e');
    noStroke();
    fill('#eef3fc');
    textSize(24);
    text('Web Audio   /   A–B', 36, 44);
    textSize(14);
    fill('#b4c1d5');
    text('48 kHz     ·     Mono     ·     2 seconds', 480, 43);
    tracks.forEach((track, i) => {
        const y = 72 + 145 * i;
        fill(active === i ? '#273546' : '#1a2331');
        rect(32, y, 696, 132, 12);
        fill(track.ink);
        textSize(18);
        text((i ? 'B     ' : 'A     ') + track.label, 56, y + 32);
        textSize(14);
        text(active === i ? 'Playing' : 'Play', 640, y + 31);
        for (let x = 0; x < track.peaks.length; x++) {
            const h = max(0.5, track.peaks[x]);
            drawingContext.fillRect(60 + x, y + 80 - h, 1, 2 * h);
        }
        if (active === i) {
            fill('#ffffff');
            rect(60 + 640 * elapsed / 2000, y + 41, 2, 78);
        }
    });
    textSize(14);
    fill('#b4c1d5');
    text('Click a waveform or press A or B to listen.', 36, 388);
    if (active < 0) noLoop();
}

function playTrack(i) {
    if (active >= 0) return;
    tracks[i].audio.play(0.7);
    started = millis();
    active = i;
    loop();
}

function mousePressed() {
    if (mouseX < 32 || mouseX > 728) return;
    if (mouseY >= 72 && mouseY < 204) playTrack(0);
    if (mouseY >= 217 && mouseY < 349) playTrack(1);
}

function keyPressed() {
    if (key.toLowerCase() === 'a') playTrack(0);
    if (key.toLowerCase() === 'b') playTrack(1);
}
