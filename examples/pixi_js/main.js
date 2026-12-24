// Starwake — sail into the falling stars, steer clear of the mines.
import { Application, Assets, Container, Graphics, Rectangle, Sprite } from 'pixi.js';
import { action, advance, goal, newGame, waterline } from './game.js';
import { createSound } from './sound.js';

const app = new Application();
window.title = 'Starwake';
await app.init({resizeTo: window, background: 0x0c1038, roundPixels: true});
document.body.appendChild(app.canvas);
const [coast, sheet] = await Promise.all([Assets.load('art/coast.png'), Assets.load('art/fleet.json')]);
coast.source.scaleMode = sheet.textureSource.scaleMode = 'nearest';
const textures = sheet.textures;
const game = newGame();
const sound = createSound(app.renderer.name !== 'canvas');
const world = app.stage.addChild(new Container());
const keys = new Set();
let halfWidth, time = 0;

function sprite(parent, texture, x, y, scale = 1) {
    const item = parent.addChild(new Sprite(typeof texture === 'string' ? textures[texture] : texture));
    item.anchor.set(0.5);
    item.position.set(x, y);
    item.scale.set(scale);
    return item;
}

function label(parent, text, x, y, size = 1, tint = 0xfff3c4) {
    const group = parent.addChild(new Container());
    group.position.set(x, y);
    group.scale.set(size);
    for (let i = 0; i < text.length; i++) {
        if (text[i] === ' ') continue;
        sprite(group, text[i], (i - (text.length - 1) / 2) * 6, 0).tint = tint;
    }
    return group;
}

sprite(world, coast, 0, 150);
const beacon = sprite(world, 'glow', 146, 134, 1.25);
beacon.tint = 0xffcc59;
const glints = Array.from({length: 40}, (_, i) => {
    const sky = i < 20;
    const x = sky ? (i * 137 % 512) - 256 : (i % 3 ? -140 : 147) + 45 * Math.sin(i * 13);
    const y = sky ? 10 + i * 43 % 115 : 203 + i * 17 % 55;
    return sprite(world, 'spark', x, y, sky ? 0.8 : 0.55);
});

const falling = world.addChild(new Container());
const drops = new Map();
function makeDrop({kind}) {
    const group = falling.addChild(new Container());
    const halo = sprite(group, 'glow', 0, 0, 1.7);
    halo.tint = kind === 'star' ? 0xffbc39 : 0xf43153;
    halo.alpha = 0.8;
    sprite(group, kind, 0, 0);
    if (kind === 'star') {
        sprite(group, 'spark', -4, -16, 0.6);
        sprite(group, 'spark', 3, -23, 0.4);
    }
    return group;
}
const preview = [
    {kind: 'mine', x: -168, y: 155}, {kind: 'star', x: -80, y: 134},
    {kind: 'star', x: 0, y: 159}, {kind: 'mine', x: 78, y: 119},
    {kind: 'star', x: 118, y: 168}
];
function drawDrops() {
    const items = game.phase === 'ready' ? preview : game.drops;
    for (const [drop, group] of drops) {
        if (items.includes(drop)) continue;
        group.destroy({children: true});
        drops.delete(drop);
    }
    for (const drop of items) {
        if (!drops.has(drop)) drops.set(drop, makeDrop(drop));
        const group = drops.get(drop);
        const wave = Math.sin(3 * time + drop.x);
        group.position.set(drop.x, drop.y + (game.phase === 'ready' ? 3 * wave : 0));
        group.rotation = wave * 0.12;
    }
}

const wake = world.addChild(new Graphics());
const boat = sprite(world, 'boat', 0, waterline - 29);
const particles = [];
function burst(kind, drop) {
    sound.play(game.phase === 'playing' ? kind : game.phase, drop.x / halfWidth);
    const tint = {star: 0xffea74, mine: 0xff5942, splash: 0x81e1ff}[kind];
    for (let i = 0; i < 10; i++) {
        const item = sprite(world, 'spark', drop.x, drop.y);
        item.tint = tint;
        particles.push({item, vx: (Math.random() - 0.5) * 125, vy: -Math.random() * 94, life: 0.55});
    }
}

const hud = world.addChild(new Container());
const score = hud.addChild(new Container());
sprite(score, 'star', 0, 0);
const digits = [sprite(score, '0', 20, 0, 2), sprite(score, '0', 32, 0, 2)];
label(score, '/' + goal, 54, 1, 1, 0x94dfff);
const hearts = Array.from({length: 3}, () => sprite(hud, 'heart', 0, 18, 1.25));
const title = sprite(world, 'title', 0, 51);
const mission = label(world, `CATCH ${goal} STARS  /  DODGE THE MINES`, 0, 96);
const message = world.addChild(new Container());
const prompt = world.addChild(new Container());
const button = prompt.addChild(new Graphics());
button.roundRect(-94, 257, 188, 23, 4).fill(0x0b0a2a);
button.roundRect(-92, 258, 184, 19, 3).fill(0xdc5c41);
button.roundRect(-92, 257, 184, 17, 3).fill(0xffce61);
button.rect(-87, 257, 174, 2).fill(0xfff1a3);
const callToAction = prompt.addChild(new Container());
const controls = label(prompt, 'MOVE WITH ARROWS OR MOUSE', 0, 289, 1, 0xb2d4f7);
const muteHint = label(prompt, 'M TO MUTE', 84, 289, 1, 0xffce61);
const unmuteHint = label(world, 'M TO UNMUTE', 0, 289, 1, 0xffce61);

let lastPhase;
function updateHUD() {
    const muted = sound.available && sound.muted;
    controls.x = sound.available ? -40 : 0;
    muteHint.visible = sound.available && !muted;
    unmuteHint.visible = muted;
    unmuteHint.x = game.phase === 'playing' ? 0 : 84;
    if (game.phase !== lastPhase) {
        lastPhase = game.phase;
        title.visible = mission.visible = game.phase === 'ready';
        hud.visible = !title.visible;
        prompt.visible = game.phase !== 'playing';
        for (const child of callToAction.removeChildren()) child.destroy({children: true});
        if (prompt.visible) {
            const verb = {ready: 'SAIL', paused: 'RESUME', won: 'REPLAY', lost: 'RETRY'}[game.phase];
            label(callToAction, 'SPACE OR CLICK TO ' + verb, 0, 266, 1, 0x32163b);
        }
        for (const child of message.removeChildren()) child.destroy({children: true});
        const heading = {paused: 'PAUSED', lost: 'SHIPWRECK!', won: 'SAFE HARBOUR!'}[game.phase];
        if (heading) {
            message.addChild(new Graphics().roundRect(-132, 39, 264, 62, 8).fill({color: 0x100f37, alpha: 0.88}));
            label(message, heading, 0, 64, 3, 0x251442);
            label(message, heading, 0, 61, 3, 0xffdc79);
            label(message, game.score === 1 ? '1 STAR CAUGHT' : game.score + ' STARS CAUGHT', 0, 88);
        }
    }
    digits[0].texture = textures[Math.floor(game.score / 10)];
    digits[1].texture = textures[game.score % 10];
    hearts.forEach((heart, i) => { heart.alpha = i < game.lives ? 1 : 0.22; });
}

function resize() {
    const {width, height} = app.screen;
    if (!width || !height) return;
    const scale = Math.min(width / 384, height / 300);
    world.position.set(width / 2, height / 2 - 150 * scale);
    world.scale.set(scale);
    halfWidth = Math.min(360, width / scale / 2);
    score.position.set(22 - halfWidth, 18);
    hearts.forEach((heart, i) => { heart.x = halfWidth - 62 + i * 20; });
    app.stage.hitArea = new Rectangle(0, 0, width, height);
}
app.renderer.on('resize', resize);
resize();
app.stage.eventMode = 'static';
app.stage.on('pointermove', event => {
    if (game.phase === 'playing') game.target = event.getLocalPosition(world).x;
});
function sail() {
    if (game.phase === 'playing') return;
    sound.play(game.phase === 'paused' ? 'resume' : 'start');
    action(game);
}
app.stage.on('pointertap', sail);
window.addEventListener('keydown', ({key, repeat}) => {
    keys.add(key);
    if (repeat) return;
    if (key === ' ' || key === 'Enter') sail();
    if (key.toLowerCase() === 'm' && sound.available) sound.toggleMute();
    if (key.toLowerCase() === 'p') {
        if (game.phase === 'playing') {
            game.phase = 'paused';
            sound.play('pause');
        } else if (game.phase === 'paused') sail();
    }
});
window.addEventListener('keyup', ({key}) => keys.delete(key));
window.addEventListener('blur', () => {
    keys.clear();
    if (game.phase === 'playing') game.phase = 'paused';
});

function update(seconds) {
    const dt = game.phase === 'paused' ? 0 : Math.min(0.05, seconds);
    time += dt;
    const previous = game.x;
    advance(game, dt, Number(keys.has('ArrowRight')) - Number(keys.has('ArrowLeft')), halfWidth, burst);
    drawDrops();
    updateHUD();
    beacon.alpha = 0.5 + 0.45 * Math.sin(time * 2);
    glints.forEach((item, i) => { item.alpha = Math.max(0, Math.sin(time * 2.3 + i * 31)); });
    boat.x = game.x;
    boat.y = waterline - 29 + 1.5 * Math.sin(time * 2.7);
    boat.rotation = 0.032 * Math.sin(time * 3) + (game.x - previous) * 0.004;
    boat.alpha = game.cooldown && Math.sin(time * 25) < 0 ? 0.45 : 1;
    wake.clear();
    for (let i = 0; i < 18; i++) {
        const x = boat.x + (i % 2 ? 1 : -1) * (8 + (i * 11 + time * 17) % 36);
        wake.rect(Math.round(x - 5), waterline + i % 5, 3 + i % 7, 1);
    }
    wake.fill({color: 0x93ecff, alpha: 0.75});
    for (let i = particles.length - 1; i >= 0; i--) {
        const particle = particles[i];
        particle.item.x += particle.vx * dt;
        particle.item.y += particle.vy * dt;
        particle.vy += 240 * dt;
        particle.life -= dt;
        particle.item.scale.set(Math.max(0, particle.life * 1.7));
        if (particle.life <= 0) {
            particle.item.destroy();
            particles.splice(i, 1);
        }
    }
}

// The first frame of a deterministic render has no elapsed ticker time.
update(0);
app.render();
app.ticker.add(ticker => update(ticker.deltaMS / 1000));
