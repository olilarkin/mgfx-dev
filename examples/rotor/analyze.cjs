// Optional offline score generator. See README.md for the input format.
const fs = require('node:fs');
const bytes = fs.readFileSync(process.argv[2]);
const samples = new Float32Array(bytes.buffer, bytes.byteOffset, bytes.length / 4);
const window = Float64Array.from({ length: 720 }, (_, j) =>
    .5 - .5 * Math.cos(j * Math.PI / 360));
const coefficients = Float64Array.from({ length: 88 }, (_, k) =>
    2 * Math.cos(Math.PI * 32 * 2 ** (k / 12) / 6000));

const cues = 235 * 25;
const gains = [26, 30, 39, 52, 68];
let line = '';
for (let i = 0; i < cues; ++i) {
    const bands = [0, 0, 0, 0, 0];
    let peak = 0, pitch = 0;
    for (let k = 0; k < coefficients.length; ++k) {
        // Goertzel magnitude at semitone intervals in a 60 ms Hann window.
        const a = coefficients[k];
        let b = 0, c = 0;
        for (let j = 0; j < window.length; ++j) {
            const v = (samples[i * 480 - 120 + j] || 0) * window[j] + a * b - c;
            c = b;
            b = v;
        }
        const magnitude = Math.sqrt(Math.max(0, b*b + c*c - a*b*c)) / 180;
        if (k < 48 && magnitude > peak) {
            peak = magnitude;
            pitch = k;
        }
        const band = k < 19 ? 0 : k < 36 ? 1 : k < 53 ? 2 : k < 70 ? 3 : 4;
        bands[band] = Math.max(bands[band], magnitude);
    }
    const q = bands.map((m, k) => Math.min(15, Math.round(Math.sqrt(m) * gains[k])));
    line += String.fromCharCode(65 + pitch % 24, 48 + Math.floor(pitch / 24) * 16 + q[0],
                                ...q.slice(1).map(v => 65 + v));
    if (i % 20 === 19 || i === cues - 1) {
        console.log('"' + line + '",');
        line = '';
    }
}
