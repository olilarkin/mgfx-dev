import test from 'node:test';
import assert from 'node:assert/strict';
import { execFile } from 'node:child_process';
import { once } from 'node:events';
import { createServer } from 'node:http';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { tmpdir } from 'node:os';
import { promisify } from 'node:util';

const home = resolve(import.meta.dirname, '..');
const exe = process.env.MGFX_JS_DEMO || resolve(home, '../../build/release/js_canvas_demo');
async function run(path, marker, frames = 8) {
    const {stdout, stderr} = await promisify(execFile)(exe, [path, '--headless', '--frames',
        String(frames), '--width', '160', '--height', '100'], {windowsHide:true, timeout:30000});
    assert.doesNotMatch(stderr, /\[JS Error\]|WebGPU device error|\[ERROR\]/);
    assert.ok(stdout.includes(marker), stdout + stderr);
}

test('binary, JSON, data and object URLs, glTF and image decoding', () =>
    run(join(home, 'assets.js'), 'Asset API checks passed'));

test('HTTP GET, HEAD, response headers, missing resource and abort', async t => {
    const server = createServer((req, res) => {
        if (req.url === '/slow') return setTimeout(() => res.end(), 100);
        if (req.url !== '/asset?a=b' || req.headers['x-test'] !== 'mgfx') {
            res.writeHead(404);
            return res.end();
        }
        res.writeHead(200, {'Content-Type':'application/octet-stream', 'Content-Length':3});
        res.end(Buffer.from([0, 128, 255]));
    });
    server.listen(0, '127.0.0.1');
    t.after(() => server.close());
    await once(server, 'listening');
    const dir = mkdtempSync(join(tmpdir(), 'mgfx-http-'));
    t.after(() => rmSync(dir, {recursive:true, force:true}));
    const path = join(dir, 'http.js');
    writeFileSync(path, `
        const base = 'http://127.0.0.1:${server.address().port}';
        const req = new Request(base + '/asset?a=b#test', {headers:{'X-Test':'mgfx'}});
        const r = await fetch(req);
        if (r.status !== 200 || r.headers.get('Content-Type') !== 'application/octet-stream' ||
            (await r.bytes()).join() !== '0,128,255') throw Error('GET');
        const head = await fetch(req, {method:'HEAD'});
        if (head.headers.get('content-length') !== '3' || (await head.text()) !== '') throw Error('HEAD');
        if ((await fetch(base + '/missing')).status !== 404) throw Error('404');
        const controller = new AbortController();
        const pending = fetch(base + '/slow', {signal:controller.signal});
        controller.abort();
        await pending.then(() => { throw Error('abort'); }, e => {
            if (e.name !== 'AbortError') throw e;
        });
        console.log('HTTP checks passed');
    `);
    await run(path, 'HTTP checks passed', 100);
});
