// Two seconds, with silent lead-in and tail for checking scheduling.
// Only standard Web Audio calls appear in this file.
const context = new AudioContext();
const voice = context.createOscillator();
const amp = context.createGain();
voice.connect(amp).connect(context.destination);
amp.gain.setValueAtTime(0, 0);
const notes = [440, 554.365, 659.255, 880];
for (let i = 0; i < notes.length; ++i) {
    const t = 0.1 + i * 0.45;
    voice.frequency.setValueAtTime(notes[i], t);
    amp.gain.setValueAtTime(0, t)
        .linearRampToValueAtTime(0.18, t + 0.02)
        .setValueAtTime(0.18, t + 0.23)
        .linearRampToValueAtTime(0, t + 0.4);
}
voice.start(0.05);
voice.stop(1.9);
