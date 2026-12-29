// Three sounds in a room, seen from above and heard through headphones.
// Turn with the left and right arrow keys (or the scroll wheel), drag the sounds
// or yourself, click a sound to switch it on or off, press Space to let
// the bee fly, 1 to 4 to change the room and P to change the binaural filters
// (compare those in the open air: two of them have a room of their own). Turning is clearest with one sound
// on its own, so only the radio plays at first.
// Needs Web Audio: ./build/cli/mgfx run examples/js_canvas/scripts/spatial_audio.js
const size = {width: 10, height: 3, depth: 7};
const walls = material => ({left: material, right: material, front: material, back: material});
/** @type {{name: string, color: string, materials?: Record<string, ResonanceAudioMaterial>, reverbGain?: number}[]} */
const rooms = [
    {name: 'Open air', color: '#26313d'},
    {name: 'Living room', color: '#c79a6b', materials: {...walls('sheet-rock'), down: 'parquet-on-concrete', up: 'acoustic-ceiling-tiles'}},
    {name: 'Brick cellar', color: '#c2684e', materials: {...walls('brick-bare'), down: 'concrete-block-coarse', up: 'brick-bare'}},
    {name: 'Marble hall', color: '#d5dbe6', materials: {...walls('marble'), down: 'marble', up: 'marble'}, reverbGain: 0.25},
];
/** @type {('ambient' | 'reverberant' | 'direct' | 'sadie')[]} */
const profiles = ['ambient', 'reverberant', 'direct', 'sadie'];
const sounds = [
    {name: 'Clock', color: '#ffc561', x: -3, z: -2, muted: true},
    {name: 'Radio', color: '#76eaca', x: 3.2, z: -1.2},
    {name: 'Bee', color: '#ff795c', x: -2.2, z: 1.6, muted: true},
];
const listener = {x: 0, z: 0, angle: 0};
let room = 1, held = null, dragged = false, turn = 0;
let profile = 0, heard = -1;  // the one chosen, and the one that plays: a new one may have to load
let applyRoom = () => {}, placeAll = () => {}, applyProfile = () => {}, applyGain = sound => {};

const available = typeof ResonanceAudio !== 'undefined';
if (available) {
    const ac = new AudioContext();
    const master = ac.createGain();
    master.gain.value = 0.7;
    master.connect(ac.destination);

    const loop = (seconds, sample) => {
        const buffer = ac.createBuffer(1, Math.round(seconds * ac.sampleRate), ac.sampleRate);
        const data = buffer.getChannelData(0);
        for (let i = 0; i < data.length; i++) data[i] = sample(i / ac.sampleRate);
        const player = ac.createBufferSource();
        player.buffer = buffer;
        player.loop = true;
        return player;
    };
    const tone = (hz, t) => Math.sin(2 * Math.PI * hz * t);
    const players = [
        // All three have plenty of high frequencies: those are what the head shades.
        loop(1, t => {
            const tick = t % 0.5;
            return Math.exp(-tick * 60) * (0.6 * tone(t < 0.5 ? 2400 : 1800, tick) + 1.4 * (Math.random() * 2 - 1));
        }),
        loop(4, t => {
            const note = t % 0.25;
            const hz = 440 * 2 ** ([0, 7, 12, 15, 3, 10, 15, 19, 5, 8, 12, 17, 7, 10, 14, 19][Math.floor(t * 4)] / 12);
            let v = 0;
            for (let h = 1; h < 9; h++) v += tone(hz * h, note) * Math.exp(-note * (5 + h)) / Math.sqrt(h);
            return 0.3 * Math.min(1, note * 400) * v;
        }),
        loop(1, t => {  // whole numbers of cycles, so that it loops
            let v = 0;
            for (let h = 1; h < 40; h++) v += tone(190 * h, t + 0.0003 * tone(7, t)) / Math.sqrt(h);
            return 0.08 * v * (1 + 0.3 * tone(23, t));
        }),
    ];
    for (const player of players) player.start();

    // A scene keeps its profile, so there is one for each, made when it is first
    // chosen. Only the one that is heard gets the sounds.
    const scenes = profiles.map(() => null);
    const current = () => scenes[heard];
    applyGain = sound => current()?.sources[sounds.indexOf(sound)].setGain(sound.muted ? 0 : 1);
    applyRoom = () => {
        const {materials, reverbGain} = rooms[room];
        if (materials) current()?.scene.setRoomProperties(size, materials, {reverbGain});
        else current()?.scene.setRoomProperties();
    };
    placeAll = () => {
        if (!current()) return;
        const {scene, sources} = current();
        sounds.forEach(({x, z}, i) => sources[i].setPosition(x, 0, z));
        scene.setListenerPosition(listener.x, 0, listener.z);
        scene.setListenerOrientation(Math.sin(listener.angle), 0, -Math.cos(listener.angle), 0, 1, 0);
    };
    applyProfile = async () => {
        const wanted = profile;
        if (!scenes[wanted]) {
            const scene = new ResonanceAudio(ac, {profile: profiles[wanted], maxSources: sounds.length});
            scenes[wanted] = {scene, sources: sounds.map(() => scene.createSource())};
        }
        try {
            await scenes[wanted].scene.ready;  // the old one plays on until then
        } catch {
            scenes[wanted] = null;  // reported by the scene: try again next time
            return;
        }
        if (wanted !== profile || wanted === heard) return;
        const old = current();
        old?.scene.output.disconnect();
        players.forEach((player, i) => {
            if (old) player.disconnect(old.sources[i].input);
            player.connect(scenes[wanted].sources[i].input);
        });
        heard = wanted;
        sounds.forEach(applyGain);
        applyRoom();
        placeAll();
        scenes[wanted].scene.output.connect(master);
    };
    applyProfile();
    ac.resume().catch(e => console.warn('No sound:', e.message));
}

const view = () => {
    const scale = Math.min((canvas.width - 80) / size.width, (canvas.height - 230) / size.depth);
    return {scale, x: canvas.width / 2, y: 100 + size.depth * scale / 2};
};
const toRoom = e => {
    const {scale, x, y} = view();
    return {x: (e.clientX - x) / scale, z: (e.clientY - y) / scale};
};
canvas.addEventListener('mousedown', e => {
    const p = toRoom(e);
    held = [...sounds, listener].find(o => Math.hypot(o.x - p.x, o.z - p.z) < 0.5) ?? null;
    dragged = false;
});
canvas.addEventListener('mousemove', e => {
    if (!held) return;
    const p = toRoom(e);
    if (!dragged && Math.hypot(held.x - p.x, held.z - p.z) < 0.1) return;
    dragged = true;
    held.orbit = false;
    held.x = Math.max(-size.width / 2, Math.min(size.width / 2, p.x));
    held.z = Math.max(-size.depth / 2, Math.min(size.depth / 2, p.z));
});
canvas.addEventListener('mouseup', () => {
    if (held && held !== listener && !dragged) {
        held.muted = !held.muted;
        applyGain(held);
    }
    held = null;
});
canvas.addEventListener('wheel', e => { listener.angle += e.deltaY * 0.01; });
document.addEventListener('keydown', e => {
    if (e.key === 'ArrowLeft') turn = -1;
    else if (e.key === 'ArrowRight') turn = 1;
    else if (e.key === ' ') sounds[2].orbit = !sounds[2].orbit;
    else if (e.key.toLowerCase() === 'p') {
        profile = (profile + 1) % profiles.length;
        applyProfile();
    } else if (rooms[Number(e.key) - 1]) {
        room = Number(e.key) - 1;
        applyRoom();
    }
});
document.addEventListener('keyup', e => { if (e.key.startsWith('Arrow')) turn = 0; });

let last = 0, flight = 5.3;
function draw(now) {
    const dt = Math.min(0.1, (now - last) / 1000);
    last = now;
    listener.angle += turn * dt * 2;
    for (const s of sounds) {
        if (!s.orbit) continue;
        flight += dt / 1.4;
        s.x = 2.6 * Math.sin(flight);
        s.z = 2.2 * Math.cos(flight);
    }
    placeAll();

    const {scale, x: cx, y: cy} = view();
    const at = o => [cx + o.x * scale, cy + o.z * scale];
    ctx.fillStyle = '#10141b';
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    const text = (label, x, y, px, color, align = /** @type {'left' | 'center'} */ ('left')) => {
        ctx.font = px + 'px sans-serif';
        ctx.textAlign = align;
        ctx.fillStyle = color;
        ctx.fillText(label, x, y);
    };
    const left = cx - size.width * scale / 2, top = cy - size.depth * scale / 2;
    text('Spatial audio', left, 50, 28, '#f6f5ea');
    text(available ? 'Wear headphones. Turn: ← →   Move: drag   On/off: click a sound   Bee: Space' : 'This build has no spatial audio',
        left, 78, 15, '#8d98a8');

    ctx.fillStyle = '#171d26';
    ctx.fillRect(left, top, size.width * scale, size.depth * scale);
    ctx.strokeStyle = rooms[room].color;
    ctx.lineWidth = room ? 8 : 2;
    ctx.strokeRect(left, top, size.width * scale, size.depth * scale);

    for (const s of sounds) {
        const [x, y] = at(s);
        ctx.strokeStyle = s.color;
        ctx.lineWidth = 2;
        for (let i = 0; i < 3 && !s.muted; i++) {
            const phase = (now / 1500 + i / 3) % 1;
            ctx.globalAlpha = 0.5 * (1 - phase);
            ctx.beginPath();
            ctx.arc(x, y, (0.25 + phase * 0.9) * scale, 0, 2 * Math.PI);
            ctx.stroke();
        }
        ctx.globalAlpha = s.muted ? 0.3 : 1;
        ctx.fillStyle = s.color;
        ctx.beginPath();
        ctx.arc(x, y, 0.22 * scale, 0, 2 * Math.PI);
        ctx.fill();
        text(s.name, x, y + 0.55 * scale, 14, s.color, 'center');
        ctx.globalAlpha = 1;
    }

    const [lx, ly] = at(listener);
    ctx.save();
    ctx.translate(lx, ly);
    ctx.rotate(listener.angle);
    ctx.fillStyle = '#f6f5ea';
    ctx.beginPath();
    ctx.moveTo(0, -0.5 * scale);
    ctx.lineTo(0.12 * scale, -0.2 * scale);
    ctx.lineTo(-0.12 * scale, -0.2 * scale);
    ctx.fill();
    for (const [x, r] of [[0, 0.27], [-0.29, 0.08], [0.29, 0.08]]) {
        ctx.beginPath();
        ctx.arc(x * scale, 0, r * scale, 0, 2 * Math.PI);
        ctx.fill();
    }
    ctx.restore();

    const step = size.width * scale / rooms.length;
    rooms.forEach(({name}, i) => text(`${i + 1}  ${name}`, left + i * step, top + size.depth * scale + 48, 16,
        i === room ? '#f6f5ea' : '#5d6877'));
    profiles.forEach((name, i) => text((i ? '' : 'P  ') + name + (i === profile && i !== heard && available ? ' …' : ''),
        left + i * step, top + size.depth * scale + 84, 16, i === profile ? '#76eaca' : '#5d6877'));
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
