import { spawnSync } from 'node:child_process';
import { readFileSync, mkdtempSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';
import pngjs from 'pngjs';
import { examples } from './examples.mjs';

const exe = process.env.MGFX_JS_CANVAS ?? resolve('../../build/release/js_canvas_demo');
const output = mkdtempSync('dist/frames-');
console.log('Screenshots in', resolve(output));

for (const name of Object.keys(examples)) {
  const script = join('dist', name + '.js');
  const screenshot = join(output, basename(script, '.js') + '.png');
  const result = spawnSync(exe, [script, '--headless', '--width', '400', '--height', '400',
    '--frames', '30', '--screenshot', resolve(screenshot)], { encoding: 'utf8', timeout: 30000 });
  if (result.error) throw result.error;
  const log = result.stdout + result.stderr;
  if (result.status !== 0 || /error|failed to load/i.test(log)) {
    throw new Error(script + '\n' + log);
  }
  const { data } = pngjs.PNG.sync.read(readFileSync(screenshot));
  if (!data.some((value, i) => i % 4 !== 3 && value !== data[i % 4])) {
    throw new Error(script + ' rendered a solid color');
  }
  console.log('PASS', script);
}
