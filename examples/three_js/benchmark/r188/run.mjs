// Run both modes against the same trusted local Three.js checkout and native CLI.
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { sweep } from './checkout.mjs';
import { probe } from './surface.mjs';
import { measureRows, report } from './measure.mjs';
import { compare } from './regression.mjs';

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
    source: { type: 'string' }, exe: { type: 'string' }, output: { type: 'string' },
    jobs: { type: 'string', default: '4' }, smoke: { type: 'boolean' }
}});
const jobs = Number(values.jobs);
if (!Number.isInteger(jobs) || jobs < 1 || jobs > 6) throw Error('Use 1–6 jobs');
if (!values.source) throw Error('Pass --source /path/to/three.js');
if (values.smoke && positionals.length) throw Error('Choose --smoke or specific examples');
const build = resolve(import.meta.dirname, '../../../../build');
const exe = resolve(values.exe || join(build, 'cli', process.platform === 'win32' ? 'mgfx.exe' : 'mgfx'));
const source = resolve(values.source);
const examples = join(source, 'examples');
const read = file => readFileSync(file, 'utf8');
const baseline = JSON.parse(read(join(import.meta.dirname, 'baseline.json')));
const git = (...args) => execFileSync('git', ['--no-optional-locks', '-C', source, ...args], { encoding: 'utf8' }).trim();
const commit = git('rev-parse', 'HEAD');
if (commit !== baseline.three || git('status', '--porcelain', '--untracked-files=no', '--', 'build', 'examples', 'test', 'src'))
    throw Error('Use a clean Three.js checkout at ' + baseline.three);
const suite = JSON.parse(read(join(examples, 'files.json')));
const cases = Object.entries(suite).flatMap(([group, names]) => names.map(name => ({ name, group })));
if (new Set(cases.map(r => r.name)).size !== cases.length || Object.keys(baseline.cases).length !== cases.length ||
    cases.some(r => !Object.hasOwn(baseline.cases, r.name) || !/^[\w-]+$/.test(r.name)))
    throw Error('The example list differs from the baseline');
const smoke = [
    'webgl_geometry_cube', 'webgl_texture3d', 'webgpu_compute_texture', 'webgpu_depth_texture',
    'webgpu_mrt_mask', 'webgpu_multiple_rendertargets', 'webgpu_shadowmap_vsm',
    'webgpu_lightprobes', 'webgpu_lightprobes_complex',
    'webgpu_camera_logarithmicdepthbuffer', 'webgpu_rendertarget_2d-array_3d'
];
const names = values.smoke ? smoke : positionals;
for (const name of names) if (!Object.hasOwn(baseline.cases, name)) throw Error('Unknown example ' + name);
const selected = cases.filter(r => !names.length || names.includes(r.name));
const capabilities = JSON.parse(execFileSync(exe, ['capabilities', '--json']));
if (capabilities.engine !== 'quickjs' || !capabilities.features.webgpu || !capabilities.features.webgl)
    throw Error('Use a QuickJS CLI with WebGPU and WebGL enabled');
const parent = resolve(values.output || join(build, 'three-r188'));
mkdirSync(parent, { recursive: true });
const root = mkdtempSync(join(parent, 'run-'));
console.log('Report directory', root);
const env = {
    source, commit, exe, capabilities, jobs, selected: selected.length,
    sha256: createHash('sha256').update(readFileSync(exe)).digest('hex'),
    baseline: baseline.mgfx, platform: process.platform, arch: process.arch
};
writeFileSync(join(root, 'environment.json'), JSON.stringify(env, null, 2));
probe(source, exe, root);
const rows = [];
for (const mode of ['adapted', 'stock']) {
    rows.push(...await sweep(env, root, mode, selected));
}
await measureRows(root, env, rows);
const changes = compare(baseline, selected.map(r => r.name), rows);
report(root, env, rows);
writeFileSync(join(root, 'changes.json'), JSON.stringify(changes, null, 2));
for (const [kind, entries] of Object.entries(changes)) {
    console.log(kind, entries.length);
    for (const entry of entries) console.log(' ', entry);
}
console.log('Report', join(root, 'index.html'));
if (changes.regressions.length) process.exitCode = 1;
