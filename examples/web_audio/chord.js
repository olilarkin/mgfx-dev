const ac = new AudioContext();
const g = ac.createGain();
g.gain.value = 0.1;
g.connect(ac.destination);
for (const pitch of [330, 440]) {
    const s = ac.createOscillator();
    s.frequency.value = pitch;
    s.connect(g);
    s.start(0.137);
    s.stop(0.811);
}
