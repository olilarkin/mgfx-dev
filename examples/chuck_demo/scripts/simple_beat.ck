// Simple beat synth with visual sync globals
// This script demonstrates how to expose variables to C++ for visualization

// Global variables for visual sync (read by C++)
global float gBPM;
global float gBeat;
global int gBar;
global float gPhase;
global float gLevel;

// Tempo
140.0 => gBPM;
gBPM / 60.0 => float beatsPerSecond;
second / beatsPerSecond => dur beatDur;

// Simple kick drum synthesis
SinOsc kick => ADSR kickEnv => dac;
kickEnv.set(5::ms, 50::ms, 0.0, 50::ms);

// Hi-hat (noise + filter)
Noise hat => BPF hatFilter => ADSR hatEnv => dac;
8000 => hatFilter.freq;
100 => hatFilter.Q;
hatEnv.set(1::ms, 30::ms, 0.0, 30::ms);
0.3 => hatEnv.gain;

// Beat counter
0 => int beatCount;

// Main loop
while (true) {
    // Update sync globals
    beatCount % 4 => int beatInBar;
    beatInBar => gBeat;
    beatCount / 4 => gBar;

    // Kick on beats 0 and 2
    if (beatInBar == 0 || beatInBar == 2) {
        80 => kick.freq;
        kickEnv.keyOn();
    }

    // Hi-hat on off-beats
    if (beatInBar == 1 || beatInBar == 3) {
        hatEnv.keyOn();
    }

    // Animate phase within beat
    now => time beatStart;
    while (now < beatStart + beatDur) {
        (now - beatStart) / beatDur => gPhase;

        // Calculate level for visualization
        kickEnv.value() + hatEnv.value() => gLevel;

        1::ms => now;
    }

    // Release envelopes
    kickEnv.keyOff();
    hatEnv.keyOff();

    beatCount++;
}
