import { createHash } from 'node:crypto';
import { execFile, execFileSync } from 'node:child_process';
import { createReadStream, existsSync, mkdirSync, readFileSync, writeFileSync, cpSync, copyFileSync, readdirSync, rmSync, renameSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { parseArgs, promisify } from 'node:util';
import { parse } from 'parse5';
import { compare, report } from './report.mjs';

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
    jobs: { type: 'string', default: '1' }, exe: { type: 'string' }, all: { type: 'boolean' }, strict: { type: 'boolean' },
    output: { type: 'string' }, 'report-only': { type: 'boolean' }
}});
const launch = promisify(execFile);
const jobs = Number(values.jobs);
if (!Number.isInteger(jobs) || jobs < 1 || jobs > 8) throw Error('--jobs expects 1 to 8');
const home = resolve(import.meta.dirname, '..');
const root = resolve(home, '../..');
const build = join(root, 'build');
const exe = resolve(values.exe || join(build, 'release', process.platform === 'win32' ? 'js_canvas_demo.exe' : 'js_canvas_demo'));
const cache = join(build, 'three-benchmark');
const source = join(cache, 'three.js-r180');
const examples = join(source, 'examples');
const output = resolve(values.output || join(cache, values.strict ? 'strict' : 'report'));
const read = path => readFileSync(path, 'utf8');
if (!existsSync(exe)) throw Error('Build js_canvas_demo or pass --exe PATH');
const help = await launch(exe, ['--help'], {windowsHide: true});
if (!(help.stdout + help.stderr).includes('--no-hidpi')) throw Error('Rebuild js_canvas_demo for --no-hidpi');
mkdirSync(cache, { recursive: true });
mkdirSync(output, { recursive: true });

async function prepare() {
    const archive = join(build, 'three-r180.tar.gz');
    if (!existsSync(archive)) {
        execFileSync('curl', ['-fL', '--retry', '2', 'https://codeload.github.com/mrdoob/three.js/tar.gz/refs/tags/r180',
            '-o', archive + '.part'], { stdio: 'inherit' });
        renameSync(archive + '.part', archive);
    }
    const hash = createHash('sha256');
    for await (const chunk of createReadStream(archive)) hash.update(chunk);
    const digest = hash.digest('hex');
    if (digest !== 'a0a5b7d6cb439e93b17a03fc8300118bf9827cff3fa352fb22730a73c9cde76b')
        throw Error('Unexpected r180 archive SHA256: ' + digest);
    const marker = join(source, '.extracted');
    if (!existsSync(marker) || read(marker).trim().toLowerCase() !== digest) {
        execFileSync('tar', ['-xzf', archive, '-C', cache, ...['examples', 'test/e2e', 'package.json', 'LICENSE']
            .map(path => 'three.js-r180/' + path)], { stdio: 'inherit' });
        writeFileSync(marker, digest);
    }
    const pkg = join(home, 'node_modules/three');
    if (JSON.parse(read(join(pkg, 'package.json'))).version !== '0.180.0') throw Error('Run npm ci in ' + home);
    // Work only on private copies. Preserve relative asset URLs in examples/.
    const local = join(source, 'node_modules/three');
    cpSync(join(pkg, 'examples/jsm'), join(local, 'examples/jsm'), { recursive: true });
    mkdirSync(join(local, 'build'), { recursive: true });
    for (const name of ['three.core.js', 'three.webgpu.js', 'three.tsl.js']) {
        const code = read(join(pkg, 'build', name)).replaceAll('Math.random() * 0xffffffff', 'Math._random() * 0xffffffff');
        writeFileSync(join(local, 'build', name), code);
    }
    for (const file of ['setup.js', 'ui.js'])
        copyFileSync(join(import.meta.dirname, file), join(examples, 'mgfx-' + file));
}

function extract(html, row) {
    const modules = [];
    const elements = [];
    function visit(node) {
        if (node.tagName === 'script' && node.attrs.some(a => a.name === 'type' && a.value === 'module'))
            modules.push(node.childNodes.map(n => n.value).join(''));
        const id = node.attrs?.find(a => a.name === 'id')?.value;
        if (id && ['div', 'span', 'button', 'p'].includes(node.tagName))
            elements.push([id, node.tagName]);
        node.childNodes?.forEach(visit);
    }
    visit(parse(html));
    if (modules.length !== 1 || !modules[0].trim()) throw Error('Expected one inline module');
    let code = modules[0];
    let preamble = "import './mgfx-setup.js';\n";
    if (!values.strict) {
        preamble += "import { mount } from './mgfx-ui.js';\nmount(" + JSON.stringify(elements) + ");\n";
        code = code.replace(/(\bfrom\s*)['"](three\/addons\/libs\/(?:lil-gui.module.min|stats.module)\.js|stats-gl)['"]/g,
            (_, prefix, name) => {
                row.adapters.push(name);
                return prefix + "'./mgfx-ui.js'";
            });
    }
    return preamble + code;
}

async function run(row, dir) {
    const script = join(examples, (values.strict ? 'mgfx-strict-' : 'mgfx-') + row.name + '.js');
    const module = extract(read(join(examples, row.name + '.html')), row);
    writeFileSync(script, module);
    writeFileSync(join(dir, 'module.js'), module);
    const actual = join(dir, 'capture.png');
    for (const file of ['capture.png', 'diff.png', 'actual.png']) rmSync(join(dir, file), { force: true });
    const child = await launch(exe, [script, '--headless', '--no-hidpi', '--width', '800', '--height', '500',
        '--frames', '8', '--screenshot', actual, '--quality', '95'],
        { encoding: 'utf8', timeout: 20000, killSignal: 'SIGKILL', maxBuffer: 4 * 1024 * 1024, windowsHide: true }).catch(error => error);
    const log = (child.stderr || '') + '\n' + (child.stdout || '');
    writeFileSync(join(dir, 'native.log'), log);
    row.exit = child.code ?? 0;
    const failure = log.split(/\r?\n/).find(s => /\[JS Error\]|\[ERROR\]|WebGPU device error|Failed to load:|Uncaught|unhandled rejection/i.test(s));
    if (child.killed) return ['timeout', 'Exceeded 20 seconds'];
    if (typeof child.code === 'string') return ['process error', child.message];
    if (child.signal || row.exit < 0 || row.exit > 255) return ['crash', child.signal || String(row.exit)];
    if (failure !== undefined) return [/WebGPU device error/i.test(failure) ? 'GPU error' : 'script error', failure];
    if (row.exit !== 0 || !existsSync(actual)) return ['capture error', 'Exit ' + row.exit];
    if (!log.includes('[benchmark] submitted')) return ['no submission', 'No GPUQueue.submit observed'];
}

await prepare();
const runner = read(join(source, 'test/e2e/puppeteer.js'));
const exceptions = new Set([...runner.split('const exceptionList = [')[1].split('];')[0]
    .matchAll(/^\s*['"]([^'"]+)['"]/gm)].map(m => m[1]));
const names = readdirSync(examples).filter(file => file.includes('webgpu_') && file.endsWith('.html'))
    .map(file => file.slice(0, -5)).sort();
for (const name of positionals) if (!names.includes(name)) throw Error('Unknown example: ' + name);
const selected = names.filter(name => positionals.length ? positionals.includes(name) : values.all || !exceptions.has(name));
if (!selected.length) throw Error('No cases selected');
console.log('Running ' + selected.length + ' examples. Output: ' + output);
const results = [];
async function benchmark(name) {
    const row = { name, excluded: exceptions.has(name), adapters: [] };
    const dir = join(output, name);
    mkdirSync(dir, {recursive: true});
    try {
        const reference = join(examples, 'screenshots', name + '.jpg');
        if (existsSync(reference)) copyFileSync(reference, join(dir, 'expected.jpg'));
        const error = await run(row, dir);
        if (error) [row.status, row.detail] = error;
        else Object.assign(row, await compare(dir));
    } catch (e) {
        row.status = 'harness error';
        row.detail = e.message;
    }
    results.push(row);
    console.log(results.length + '/' + selected.length, name, row.status, row.detail?.slice(0, 115) || '');
    if (results.length % 10 === 0) report(output, results, values.strict, selected.length);
}
const pending = selected.values();
await Promise.all(Array.from({length: jobs}, async () => {
    for (const name of pending) await benchmark(name);
}));
results.sort((a,b) => a.name.localeCompare(b.name));
const summary = report(output, results, values.strict, selected.length);
console.log(summary.combined.counts, join(output, 'index.html'));
if (!values['report-only'] && results.some(r => r.status !== 'pass')) process.exitCode = 1;
