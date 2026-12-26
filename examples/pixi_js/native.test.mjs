// Run the real CLI in a temporary project, including from a nested entry point.
import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { PNG } from 'pngjs';

const here = fileURLToPath(new URL('.', import.meta.url));
const cli = resolve(process.env.MGFX_CLI ?? join(here, '../../build/cli', process.platform === 'win32' ? 'mgfx.exe' : 'mgfx'));
const cwd = mkdtempSync(join(tmpdir(), 'mgfx-pixi-'));
after(() => rmSync(cwd, {recursive: true, force: true}));
for (const path of ['node_modules/pixi.js/dist/pixi.mjs', 'node_modules/pixi.js/LICENSE', 'art', 'game.js', 'main.js', 'sound.js'])
    cpSync(join(here, path), join(cwd, path), {recursive: true});
mkdirSync(join(cwd, 'src'));

function run(...args) {
    // Keep the tests inaudible and inspect the actual output sent to SDL.
    const env = {...process.env, SDL_AUDIO_DRIVER: 'disk', SDL_AUDIO_DISK_OUTPUT_FILE: join(cwd, 'output.raw')};
    const result = spawnSync(cli, args, {cwd, env, encoding: 'utf8', timeout: 30000});
    assert.ifError(result.error);
    assert.equal(result.status, 0, result.stdout + result.stderr);
    assert.doesNotMatch(result.stderr, /"severity":"error"/);
    return result.stdout;
}
const {features} = JSON.parse(run('capabilities', '--json'));

function render(entry, rasterArgs) {
    const args = rasterArgs
        ? ['render', entry, ...rasterArgs, '-o']
        : ['run', entry, '--headless', '--no-hidpi', '--frames', '12', '--screenshot'];
    const output = run(...args, entry + '.png', '--width', '320', '--height', '180', '--diagnostics=json');
    const {width, height, data} = PNG.sync.read(readFileSync(join(cwd, entry + '.png')));
    assert.equal(width, 320);
    assert.equal(height, 180);
    function count(test, left, top, right, bottom) {
        let total = 0;
        for (let y = top; y < bottom; y++) for (let x = left; x < right; x++) {
            const i = (y * width + x) * 4;
            if (test(data[i], data[i + 1], data[i + 2])) total++;
        }
        return total;
    }
    return {output, count};
}

function probe(renderer) {
    return `
        import { Application, Assets, Graphics, Sprite, Text } from 'pixi.js';
        const app = new Application();
        await app.init({width: 160, height: 90, ${renderer === 'webgl' ? "preference: ['webgl']" : ''}});
        if (app.renderer.name !== '${renderer}') throw Error('Wrong renderer');
        const sheet = await Assets.load('../art/fleet.json');
        const heart = new Sprite(sheet.textures.heart);
        heart.position.set(16, 18);
        heart.eventMode = 'dynamic';
        const label = new Text({text: 'START', style: {fill: 0xffb733, fontSize: 17}});
        label.position.set(42, 14);
        app.stage.addChild(heart, label, new Graphics().rect(10, 60, 80, 8).fill(0x0099ff));
        let clicks = 0, ticks = 0;
        heart.on('pointertap', event => {
            if (event.global.x !== 22 || event.global.y !== 24) throw Error('Incorrect pointer scale');
            label.text = 'SAILING';
            clicks++;
        });
        app.ticker.add(() => {
            if (++ticks === 3) {
                for (const type of ['mousedown', 'mouseup'])
                    document.dispatchEvent(new MouseEvent(type, {clientX: 44, clientY: 48}));
            }
            if (ticks === 5 && clicks === 1) console.log('PixiJS input passed');
        });
    `;
}

function check(entry) {
    const {output, count} = render(entry);
    assert.match(output, /PixiJS input passed/);
    assert.ok(count((r,g,b) => r > 175 && b < 130, 32, 36, 58, 60) > 80, 'red heart from atlas');
    assert.ok(count((r,g,b) => r > 180 && g > 100 && b < 100, 84, 26, 300, 76) > 80, 'gold text');
    assert.ok(count((r,g,b) => b > 240 && r < 20, 24, 122, 174, 134) > 1500, 'blue rectangle');
}

for (const renderer of ['webgpu', 'webgl']) {
    test(renderer + ' sprites, text, ticker and pointer input', {skip: !features[renderer]}, () => {
        writeFileSync(join(cwd, 'src/check.js'), probe(renderer));
        check('src/check.js');
    });
}

test('destroying a Pixi application leaves the host GPU available', {skip: !features.webgpu}, () => {
    writeFileSync(join(cwd, 'lifecycle.js'), `
        import * as PIXI from 'pixi.js';
        const app = new PIXI.Application();
        await app.init({width: 320, height: 180});
        app.render();
        app.destroy(true, {children: true});
        const renderer = await PIXI.autoDetectRenderer({width: 320, height: 180});
        if (renderer.name !== 'webgpu') throw Error('Expected WebGPU');
        renderer.render(new PIXI.Graphics().rect(4, 4, 310, 170).fill(0xffcc66));
    `);
    const {count} = render('lifecycle.js');
    assert.ok(count((r,g,b) => r > 235 && g > 170 && b < 130, 8, 8, 310, 170) > 48000);
});

test('TypeScript uses the same adapter from source and a bundle', () => {
    writeFileSync(join(cwd, 'src/check.ts'), probe('webgpu').replace('let clicks', 'let clicks: number'));
    check('src/check.ts');
    run('compile', 'src/check.ts', '--bundle-only', '--include', 'art', '-o', 'check.bundle');
    check('check.bundle');
});

function checkTitle({count}) {
    assert.ok(count((r,g,b) => r > 220 && g > 120 && b < 140, 75, 15, 245, 45) > 550, 'title');
    assert.ok(count((r,g,b) => r > 220 && g < 110 && b < 100, 138, 110, 182, 148) > 15, 'sail');
}

test('packaged game renders its title and boat', () => {
    run('compile', 'main.js', '--bundle-only', '--include', 'art', '-o', 'game.bundle');
    checkTitle(render('game.bundle'));
});

test('Web Audio pans pickups, silences muted hits and resumes', {skip: !features.webAudio}, () => {
    writeFileSync(join(cwd, 'effects.js'), `
        import { createSound } from './sound.js';
        const sound = createSound();
        sound.play('star', -1);
        setTimeout(() => { sound.toggleMute(); sound.play('mine'); }, 450);
        setTimeout(() => sound.toggleMute(), 950);
        setTimeout(() => sound.play('star', 1), 1200);
        setTimeout(() => window.close(), 1650);
    `);
    run('run', 'effects.js', '--headless', '--diagnostics=json');
    const raw = readFileSync(join(cwd, 'output.raw'));
    const pcm = new Float32Array(raw.buffer, raw.byteOffset, raw.byteLength / 4);
    assert.ok(pcm.length > 48000 * 2, 'at least one second of stereo output');
    assert.ok(pcm.every(sample => Math.abs(sample) < 1), 'finite, unclipped samples');
    function energy(start, end) {
        const total = [0, 0];
        for (let i = Math.floor(start * pcm.length); i < end * pcm.length; i++)
            total[i % 2] += pcm[i] ** 2;
        return total;
    }
    const left = energy(0, 0.22);
    const silent = energy(0.3, 0.5);
    const right = energy(0.68, 1);
    assert.ok(left[0] > 1 && left[0] > 4 * left[1], 'left star');
    assert.ok(silent[0] + silent[1] < 0.001, 'mine muted');
    assert.ok(right[1] > 1 && right[1] > 4 * right[0], 'right star after unmute');
});

test('raster renderer starts on frame zero and replays keyboard and mouse input', () => {
    checkTitle(render('main.js', ['--time', '0']));
    writeFileSync(join(cwd, 'input.txt'), '3 keydown Space\n4 keyup Space\n8 mousemove 226 140\n');
    const {count} = render('main.js', ['--fps', '60', '--time', '0.75', '--events', 'input.txt']);
    const red = (r,g,b) => r > 220 && g < 110 && b < 100;
    assert.ok(count(red, 204, 110, 248, 148) > 15, 'sail moved right');
    assert.equal(count(red, 138, 110, 182, 148), 0, 'boat left the starting point');
    assert.ok(count(red, 270, 0, 320, 18) > 30, 'lives shown');
});
