// Exercise ResonanceAudio through a stereo meter. Runs without audio hardware
// when SDL_AUDIO_DRIVER=dummy.
const assert = (condition, label) => { if (!condition) throw Error(label); };
const throws = (Type, action, label) => {
    try { action(); } catch (e) { assert(e instanceof Type, label + ': ' + e); return; }
    throw Error(label + ': expected an exception');
};

async function testSpatialAudio() {
    const ac = new AudioContext();
    await ac.audioWorklet.addModule('spatial_audio_meter.js');
    const meter = new AudioWorkletNode(ac, 'meter', {processorOptions: {numInputChannels: 2}});
    const blocks = [];
    meter.port.onmessage = ({data}) => blocks.push(data);
    meter.connect(ac.destination);

    const scene = new ResonanceAudio(ac, {maxSources: 2});
    scene.output.connect(meter);
    const noise = ac.createBuffer(1, 48000, 48000);
    noise.getChannelData(0).forEach((_, i, data) => { data[i] = Math.random() * 0.4 - 0.2; });
    const play = destination => {
        const player = ac.createBufferSource();
        player.buffer = noise;
        player.loop = true;
        player.connect(destination);
        player.start();
        return player;
    };
    await ac.resume();
    await scene.ready;  // browsers load the renderer first

    // Skips the blocks that may have begun before the last change.
    const measure = async (skip = 4) => {
        blocks.length = 0;
        while (blocks.length < skip + 4) await new Promise(resolve => setTimeout(resolve, 5));
        const sum = ear => blocks.slice(skip).reduce((total, block) => total + block[ear], 1e-20) / (blocks.length - skip);
        const left = sum(0), right = sum(1);
        return {balance: 10 * Math.log10(left / right), level: 10 * Math.log10(left + right)};
    };
    const balance = async (low, high, label) => {
        const {balance} = await measure();
        assert(balance > low && balance < high, `${label}: ${balance.toFixed(1)} dB`);
    };

    const source = scene.createSource({position: [-2, 0, 0]});
    play(source.input);
    await balance(6, 20, 'left');
    source.setPosition(2, 0, 0);
    await balance(-20, -6, 'right');
    source.setPosition(0, 0, -2);
    await balance(-1, 1, 'front');
    const {level} = await measure();

    scene.setListenerOrientation(1, 0, 0, 0, 1, 0);
    await balance(6, 20, 'listener facing right');
    // The same turn as a matrix: right is +z, up +y and backward -x.
    scene.setListenerOrientation(0, 0, -1, 0, 1, 0);
    scene.setListenerFromMatrix({elements: [0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 0, 1]});
    await balance(6, 20, 'listener matrix');
    scene.setListenerFromMatrix([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);
    await balance(-1, 1, 'identity matrix');

    source.setGain(0.5);
    assert(Math.abs((await measure()).level - level + 6) < 1, 'gain');
    source.setGain(1);
    source.setMinDistance(2000);
    source.setMaxDistance(3000);
    source.setMinDistance(1);
    source.setOcclusion(3);
    assert((await measure()).level < level - 6, 'occlusion');
    source.setOcclusion(0);

    // A second source, and the limit
    const other = scene.createSource({position: [2, 0, 0], gain: 1, rolloff: 'none', forward: [1, 0, 0], alpha: 0.5, sharpness: 2});
    throws(RangeError, () => scene.createSource(), 'too many sources');
    source.setPosition(-2, 0, 0);
    await balance(6, 20, 'an unconnected source is silent');
    other.setDirectivityPattern(0);
    other.setRolloff('logarithmic');
    play(other.input);
    await balance(-2, 2, 'both sides');
    other.destroy();
    other.destroy();
    await balance(6, 20, 'destroyed source');
    throws(Error, () => other.setPosition(0, 0, 0), 'use after destroy');
    const reused = scene.createSource({position: [2, 0, 0]});
    await balance(6, 20, 'the old input does not reach a reused source');
    reused.destroy();

    // Options that throw do not use up the last free source.
    throws(RangeError, () => scene.createSource({gain: 0, rolloff: 'steep'}), 'rolloff option');
    throws(Error, () => scene.createSource({position: [NaN, 0, 0]}), 'NaN position option');
    const retried = scene.createSource({position: [2, 0, 0]});
    play(retried.input);
    await balance(-2, 2, 'a source after failed ones');
    retried.destroy();

    // Reverb outlasts the sound, and only with a room.
    const walls = Object.fromEntries(['left', 'right', 'up', 'down', 'front', 'back'].map(w => [w, 'marble']));
    source.input.gain.value = 0;
    const silent = (await measure(16)).level;
    source.input.gain.value = 1;
    scene.setRoomProperties({width: 8, height: 4, depth: 8}, walls);
    await measure(16);
    source.input.gain.value = 0;
    const tail = (await measure()).level;
    assert(silent < -100 && tail > -70, `reverb: ${silent.toFixed(1)}, ${tail.toFixed(1)} dB`);
    scene.setRoomProperties();
    source.input.gain.value = 1;

    throws(RangeError, () => scene.setRoomProperties({width: 1, height: 1, depth: 1}, {left: 'cheese'}), 'material');
    throws(RangeError, () => source.setRolloff('steep'), 'rolloff');
    throws(Error, () => source.setPosition(NaN, 0, 0), 'NaN position');
    throws(Error, () => source.setPosition(1, 2), 'missing coordinate');
    throws(RangeError, () => new ResonanceAudio(ac, {maxSources: 0}), 'maxSources');
    throws(RangeError, () => new ResonanceAudio(ac, {ambisonicOrder: 4}), 'ambisonicOrder');
    throws(RangeError, () => new ResonanceAudio(ac, {profile: 'stereo'}), 'profile');
    throws(TypeError, () => new ResonanceAudio(), 'context');
    scene.output.disconnect();
    for (const options of [{ambisonicOrder: 1}, {ambisonicOrder: 2}, {profile: 'sadie'}, {profile: 'direct'},
                           {profile: 'reverberant'}]) {
        const small = new ResonanceAudio(ac, {...options, maxSources: 1});
        await small.ready;
        small.output.connect(meter);
        play(small.createSource({position: [-2, 0, 0]}).input);
        await balance(3, 20, JSON.stringify(options));
        small.output.disconnect();
    }
    await ac.close();
}

testSpatialAudio()
    .then(() => console.log('Spatial audio passed'), e => console.error('Spatial audio failed:', e.message))
    .then(() => window.close());
function render() { requestAnimationFrame(render); }
render();
