import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { Jimp } from 'jimp';
import { compare } from './report.mjs';

test('compare visible RGB at the upstream strict 0.3% cutoff', async t => {
    const dir = mkdtempSync(join(tmpdir(), 'mgfx-three-'));
    t.after(() => rmSync(dir, {recursive: true, force: true}));
    const path = join(dir, 'capture.png');
    assert.equal((await compare(dir)).status, 'missing reference');
    await new Jimp({width: 400, height: 250, color: 0x000000ff}).write(join(dir, 'expected.jpg'));
    const image = new Jimp({width: 800, height: 500, color: 0x00000000});
    await image.write(path);
    assert.equal((await compare(dir)).percent, 0);
    // White rectangles over transparent black. Scale by exactly 2 in each axis.
    for (const width of [58, 60]) {
        image.scan(0, 0, width, 20, (x, y) => image.setPixelColor(0xffffffff, x, y));
        await image.write(path);
        const result = await compare(dir);
        assert.equal(result.percent, width === 58 ? 0.29 : 0.3);
        assert.equal(result.status, width === 58 ? 'pass' : 'mismatch');
    }
    await image.scale(0.5).write(path);
    await assert.rejects(compare(dir), /Expected 800x500/);
});
