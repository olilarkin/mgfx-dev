// Run a trusted local Three.js r188 checkout with the native mgfx CLI.
import { execFile } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync,
    symlinkSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { promisify } from 'node:util';
import { parse } from 'parse5';

const here = import.meta.dirname;
const read = file => readFileSync(file, 'utf8');
const launch = promisify(execFile);

// Keep all generated scripts outside the checkout. Preserve both Three.js import maps.
function stage({ source, work, examples, adapted }, gpu) {
    const link = (from, to) => symlinkSync(from, to, 'dir');
    const dir = join(work, gpu ? 'webgpu' : 'default', 'examples');
    const pkg = join(dir,'node_modules/three');
    mkdirSync(pkg,{recursive:true});
    for (const file of readdirSync(examples,{withFileTypes:true})) {
        if (file.isDirectory() && file.name !== 'node_modules') link(join(examples, file.name), join(dir, file.name));
    }
    link(examples, join(pkg, 'examples'));
    for (const name of ['src', 'test', 'build']) link(join(source, name), join(dir, '..', name));
    copyFileSync(join(here,'observe.js'),join(dir,'observe.js'));
    if (!adapted) {
        link(join(source, 'build'), join(pkg, 'build'));
        return dir;
    }
    // Match the page's alias for 'three'. Keep the renderer's UUID draws out
    // of the seeded random stream, just as the upstream image tests do.
    mkdirSync(join(pkg, 'build'));
    for (const file of ['three.core.js','three.module.js','three.webgpu.js','three.tsl.js','three.nodes.js']) {
        let code = read(join(source,'build',file));
        if (gpu && file === 'three.module.js') code = "export * from 'three/webgpu';";
        code = code.replaceAll('Math.random() * 0xffffffff','Math._random() * 0xffffffff');
        writeFileSync(join(pkg,'build',file),code);
    }
    link(join(pkg, 'build'), join(dir, 'build'));
    symlinkSync(join(examples,'jsm/libs/tween.module.js'),join(dir,'tween'));
    for (const file of ['ui.js','inspector.js','clock.js']) copyFileSync(join(here,file),join(dir,file));
    return dir;
}

function extract(row, examples, adapted) {
    const modules = [], elements = [];
    row.adapters = [];
    row.external = [];
    function visit(node) {
        const attr = key => node.attrs?.find(a => a.name === key)?.value;
        if (node.tagName === 'script') {
            const code = node.childNodes.map(n => n.value).join('');
            if (attr('type') === 'module') modules.push(code);
            if (attr('id') && attr('type')?.includes('shader')) elements.push([attr('id'),'script',code]);
            if (attr('src')) row.external.push(attr('src'));
            if (attr('type') === 'importmap') {
                const imports = JSON.parse(code).imports;
                row.map = imports.three;
                row.external.push(...Object.keys(imports).filter(k => /^https?:/.test(imports[k])));
            }
        }
        if (attr('id') && ['div','span','button','p'].includes(node.tagName)) elements.push([attr('id'),node.tagName]);
        node.childNodes?.forEach(visit);
    }
    visit(parse(read(join(examples,row.name+'.html'))));
    if (modules.length !== 1 || !modules[0].trim()) throw Error('Expected one inline module');
    let code = modules[0];
    let preamble = "import './observe.js';\n";
    if (adapted) {
        preamble += "import './clock.js';\nimport { mount } from './ui.js';\nmount(" + JSON.stringify(elements) + ");\n";
        code = code.replace(/(\bfrom\s*)['"](three\/addons\/(?:libs\/(?:lil-gui.module.min|stats.module)|inspector\/Inspector)\.js)['"]/g,
            (_, prefix, name) => {
                row.adapters.push(name);
                return prefix + (name.includes('Inspector') ? "'./inspector.js'" : "'./ui.js'");
            });
    }
    return preamble + code;
}

async function run(row, { exe, work, output, examples, adapted, webgpu, standard }) {
    const dir = join(output,row.name);
    mkdirSync(dir,{recursive:true});
    const code = extract(row, examples, adapted);
    const script = join(row.map === '../build/three.webgpu.js' ? webgpu : standard,row.name+'.js');
    writeFileSync(script,code);
    writeFileSync(join(dir,'module.js'),code);
    const capture = join(dir,'capture.png');
    const child = await launch(exe,['run',script,'--headless','--no-hidpi','--width','800','--height','500',
        '--frames','8','--screenshot',capture,'--diagnostics=json'],{cwd:work, timeout:20000, killSignal:'SIGKILL',
        maxBuffer:4*1024*1024,encoding:'utf8'}).catch(error => error);
    const log = (child.stderr || '')+'\n'+(child.stdout || '');
    writeFileSync(join(dir,'native.log'), log);
    row.exit = child instanceof Error ? child.code : 0;
    row.gl = log.includes('[draw] gl');
    row.gpu = log.includes('[draw] gpu') && log.includes('[draw] submit');
    row.submitted = log.includes('[draw] submit');
    const failure = log.split(/\r?\n/).find(s => /"severity":"error"|\[JS Error\]|\[ERROR\]|\[GL error\]|WebGPU device error|Failed to load:|Uncaught|unhandled rejection|THREE.*(?:shader error|validation error)/i.test(s));
    row.deviceError = /WebGPU device error/i.test(log);
    if (child.killed) return ['timeout','20s'];
    if (child.signal) return ['crash',child.signal];
    if (typeof child.code === 'string') return ['process error',child.message];
    if (failure) {
        let detail = failure;
        try { detail = JSON.parse(failure).message; } catch {}
        return ['error',detail.trim()];
    }
    if (row.exit || !existsSync(capture)) return ['capture error',String(row.exit)];
    if (!row.gl && !row.gpu) return ['no draw',row.submitted ? 'submit only' : ''];
    return ['draw',''];
}

export async function sweep({source, exe, jobs}, root, mode, selected) {
    const examples = join(source, 'examples');
    const adapted = mode === 'adapted';
    const output = join(root, mode);
    mkdirSync(output);
    const work = mkdtempSync(join(output,'work-'));
    const runner = read(join(source, 'test/e2e/puppeteer.js'));
    const exceptions = new Set([...runner.split('const exceptionList = [')[1].split('];')[0]
        .matchAll(/^\s*['"]([^'"]+)['"]/gm)].map(m => m[1]));
    const paths = { source, work, examples, adapted };
    const standard = stage(paths, false);
    const webgpu = adapted ? stage(paths, true) : standard;
    const options = { exe, work, output, examples, adapted, webgpu, standard };
    const rows = selected.map(r => ({ ...r, mode }));
    const pending = rows.values();
    let count = 0;
    await Promise.all(Array.from({length:jobs},async () => {
        for (const row of pending) {
            row.excluded = exceptions.has(row.name);
            try { [row.status,row.detail] = await run(row, options); }
            catch (e) { row.status = 'harness error'; row.detail = e.message; }
            writeFileSync(join(output,row.name,'row.json'),JSON.stringify(row,null,2));
            if (++count % 50 === 0 || count === rows.length) console.log(mode, count, '/', rows.length);
        }
    }));
    rmSync(work, {recursive:true, force:true});
    return rows;
}
