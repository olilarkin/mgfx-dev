// Build once, on the first user gesture. Reuse the same Web Audio nodes
// across pickups and restarts, even during a long session.
function buildEffects(audio) {
    const master = audio.createGain();
    master.connect(audio.destination);

    // Each voice sweeps an oscillator or a noise filter through a short
    // envelope. Schedule on the audio clock, independently of Pixi's ticker.
    function voice(source) {
        const level = audio.createGain();
        level.gain.value = 0;
        const panner = audio.createStereoPanner();
        source.connect(level).connect(panner).connect(master);
        return (time, pan, from, to, peak, duration, attack = 0.004) => {
            // A plain .value change is smoothed for 50 ms by LabSound.
            // Pan at the onset so a short hit starts on the correct side.
            panner.pan.cancelScheduledValues(time);
            panner.pan.setValueAtTime(pan, time);
            source.frequency.cancelScheduledValues(time);
            source.frequency.setValueAtTime(from, time);
            source.frequency.exponentialRampToValueAtTime(to, time + duration * 0.6);
            const gain = level.gain;
            gain.cancelScheduledValues(time);
            gain.setValueAtTime(0, time);
            gain.linearRampToValueAtTime(peak, time + attack);
            gain.exponentialRampToValueAtTime(0.0001, time + duration);
            gain.linearRampToValueAtTime(0, time + duration + 0.005);
        };
    }

    function oscillator(type) {
        const node = audio.createOscillator();
        node.type = type;
        const trigger = voice(node);
        node.start();
        return trigger;
    }
    const glint = oscillator('sine');
    const shimmer = oscillator('sine');
    const impact = oscillator('triangle');
    const bubble = oscillator('sine');

    // A looping noise bed only reaches the speakers through a triggered
    // filter. Keep its random sequence separate from the game's drop positions.
    const noise = audio.createBufferSource();
    noise.buffer = audio.createBuffer(1, audio.sampleRate / 2, audio.sampleRate);
    const samples = noise.buffer.getChannelData(0);
    let seed = 42;
    for (let i = 0; i < samples.length; i++) {
        seed = (Math.imul(1664525, seed) + 1013904223) >>> 0;
        samples[i] = seed / 2147483648 - 1;
    }
    noise.loop = true;
    const filter = audio.createBiquadFilter();
    filter.type = 'bandpass';
    filter.Q.value = 0.8;
    const spray = voice(filter);
    noise.connect(filter);
    noise.start();

    function play(kind, x) {
        const t = audio.currentTime + 0.012;
        const pan = 0.8 * Math.max(-1, Math.min(1, x));
        switch (kind) {
            case 'start':
                spray(t, 0, 420, 3400, 0.35, 0.42, 0.07);
                bubble(t, 0, 220, 940, 0.14, 0.28);
                break;
            case 'pause':
            case 'resume':
                bubble(t, 0, 530, kind === 'pause' ? 180 : 1120, 0.14, 0.12);
                break;
            case 'star':
            case 'won':
                glint(t, pan, 1050, 1720, 0.18, 0.33);
                shimmer(t, pan, 2370, 2660, 0.07, 0.24);
                if (kind === 'won') {
                    spray(t, 0, 550, 5800, 0.4, 1.1, 0.25);
                    bubble(t + 0.055, 0, 360, 2950, 0.13, 0.85, 0.12);
                }
                break;
            case 'splash':
                spray(t, pan, 3700, 780, 0.24, 0.29, 0.016);
                bubble(t + 0.025, pan, 380, 800, 0.09, 0.14);
                break;
            case 'mine':
            case 'lost':
                impact(t, pan, 155, 35, 0.43, 0.52);
                spray(t, pan, 2900, 120, 0.65, 0.68);
                if (kind === 'lost') bubble(t + 0.08, 0, 420, 58, 0.17, 1.2, 0.09);
                break;
        }
    }
    return {play, mute: muted => master.gain.setTargetAtTime(muted ? 0 : 1, audio.currentTime, 0.004)};
}

export function createSound(enabled = true) {
    let available = enabled && typeof AudioContext !== 'undefined';
    let muted = false;
    let effects;
    function play(kind, x = 0) {
        if (!available || muted) return;
        if (!effects) {
            let audio;
            function disable(error) {
                available = false;
                effects = undefined;
                audio?.close().catch(() => {});
                console.warn('Sound disabled:', error.message);
            }
            try {
                audio = new AudioContext();
                effects = buildEffects(audio);
                audio.resume().catch(disable);
            } catch (error) {
                disable(error);
                return;
            }
        }
        effects.play(kind, x);
    }
    return {
        play,
        get available() { return available; },
        get muted() { return muted; },
        toggleMute() {
            muted = !muted;
            effects?.mute(muted);
            if (!muted) play('resume');
        }
    };
}
