// Use the checkout's actual RGB metric, box filter and JPEG decoder.
import { readFileSync, writeFileSync, existsSync, copyFileSync } from 'node:fs';
import { join } from 'node:path';
import { PNG } from 'pngjs';

const read = file => readFileSync(file,'utf8');

const builds = {'three/webgpu':'three.webgpu.js','three/webgl':'three.module.js',
    'three/three.nodes.js':'three.nodes.js','three/three.core.js':'three.core.js'};

function sourceLine(src, lines, file, n, dir, row) {
    const path = builds[file] ? join(src,'build',builds[file]) :
        file === row.name+'.js' ? join(dir,'module.js') :
        file.startsWith('three/addons/') ? join(src,'examples/jsm',file.slice(13)) : null;
    if (!path || !existsSync(path)) return '';
    if (!lines.has(path)) lines.set(path,read(path).split('\n'));
    return lines.get(path)[n-1]?.trim().slice(0,200) || '';
}

function categorize(dir, r) {
    const msg = r.detail.split('\n')[0];
    const site = r.site || '';
    if (r.status !== 'error') return r.status;
    if (/three\/three.nodes.js/.test(msg)) return 'three.nodes.js';
    if (/pushErrorScope/.test(r.statement)) return site.includes('49553') ? 'compute error scopes' : 'render error scopes';
    if (/createQuerySet|drawIndexedIndirect|drawIndirect|clearBufferfv/.test(r.statement)) return 'missing GPU or GL call';
    if (site === 'three/webgpu:39225') return 'transform feedback';
    if (/getUniformBlockIndex/.test(r.statement)) return 'uniform blocks';
    if (/could not load module|Ammo is not defined/.test(msg)) return 'module or external dependency';
    if (/DOMParser/.test(msg)) return 'DOMParser';
    if (/WebAssembly|MeshoptDecoder|libs\/(basis|draco)/.test(msg)) return 'decoder or decoder path';
    if (/WebGPU device error/.test(msg)) return msg.includes('Attachment state') ? 'pipeline attachments' : 'other GPU validation';
    if (/Could not allocate WebGL/.test(msg) && /offsetWidth/.test(read(join(dir, 'module.js')))) return 'panel dimensions';
    if (/GL error|WebGL drawing buffer/.test(msg)) return 'WebGL error';
    if (/(lineWidth|fillStyle|font|createRadialGradient|createLinearGradient|getImageData|drawImage|fillRect|putImageData|measureText|scale|clearRect)' of null/.test(msg)) return '2D context';
    if (/URLSearchParams/.test(msg)) return 'URLSearchParams';
    if (/createPanner|createMediaElementSource|copyToChannel/.test(r.statement)) return 'Web Audio API';
    if (/VideoTexture|video\.play|requestVideoFrameCallback|audioElement\.play/.test(r.statement)) return 'media element';
    if (/setAttribute|classList|document\.|matchMedia/.test(r.statement)) return 'page or event API';
    if (/\.options\(|\.setValue\(|guiAnimationsFolder|paramList|\.debounce\(|inspector\.onExtension/.test(r.statement)) return 'panel adapter';
    if (/Unsupported element: div/.test(msg)) return 'div element';
    if (/LoadingScreen.js:327/.test(site)) return 'LoadingScreen shadow DOM';
    if (/Unsupported element|appendChild|clientLeft|clientWidth|textContent|innerHTML|addEventListener|removeEventListener|document\.|location is not defined/.test(msg)) return 'page or event API';
    return 'other first error';
}

function annotate(src, lines, dir, r) {
    const log = existsSync(join(dir,'native.log')) ? read(join(dir,'native.log')) : '';
    const messages = log.split('\n').filter(l=>l.startsWith('{"schemaVersion"')).map(l=>JSON.parse(l));
    r.warnings = [...new Set(messages.filter(m=>m.severity === 'warning').map(m=>m.message))];
    const error = messages.find(m=>m.severity === 'error');
    if (error) {
        const match = (error.stack || error.message).match(/\(([^()\n]+):(\d+):\d+\)/);
        let file = error.file?.split('/examples/').at(-1) || match?.[1];
        const line = error.line || match?.[2];
        if (file && line) {
            if (file === 'webgpu' || file === 'webgl') file = 'three/'+file;
            r.site = file+':'+line;
            r.statement = sourceLine(src, lines, file, line, dir, r);
        }
    }
    r.reason = categorize(dir, r);
}

async function measure(Image, dir, r, reference) {
    const shot = join(dir,'capture.png');
    const ref = await Image.read(reference);
    const image = await Image.read(shot);
    if (image.width !== 800 || image.height !== 500) throw Error(dir+' unexpected size');
    for (let i=3;i<image.data.length;i+=4) image.data[i]=255;
    image.scale(0.5);
    r.flat = image.data.every((v,i)=>v===image.data[i%4]);
    if (ref.width !== image.width || ref.height !== image.height) {
        r.detail = 'Reference dimensions '+ref.width+' × '+ref.height;
        writeFileSync(join(dir,'actual.png'),PNG.sync.write(image.bitmap));
        return;
    }
    const diff = image.clone();
    r.pixels = ref.compare(image,diff,0.1);
    r.percent = r.pixels/1000;
    r.match = !r.flat && r.pixels < 100;
    for (const [file,img] of [['actual',image],['diff',diff]]) {
        writeFileSync(join(dir,file+'.png'),PNG.sync.write(img.bitmap));
    }
}

export async function measureRows(root, env, rows) {
    const src = env.source;
    // Use the pinned checkout's image code with this package's locked decoders.
    const imageModule = read(join(src,'test/e2e/image.js'))
        .replace("'pngjs'", JSON.stringify(import.meta.resolve('pngjs')))
        .replace("'jpeg-js'", JSON.stringify(import.meta.resolve('jpeg-js')));
    const {Image} = await import('data:text/javascript;base64,'+Buffer.from(imageModule).toString('base64'));
    const runner = read(join(src,'test/e2e/puppeteer.js'));
    if (!runner.includes('const pixelThreshold = 0.1;') || !runner.includes('const maxDifferentPixels = 0.1;'))
        throw Error('Review upstream cutoffs before running');
    const lines = new Map();
    for (const row of rows) {
        const dir = join(root, row.mode, row.name);
        const path = join(src, 'examples/screenshots', row.name + '.jpg');
        if (row.mode === 'stock') copyFileSync(path, join(dir, 'expected.jpg'));
        annotate(src, lines, dir, row);
        if (row.status === 'draw') await measure(Image, dir, row, path);
    }
    for (const mode of ['stock', 'adapted']) {
        const group = rows.filter(r => r.mode === mode);
        console.log(mode, group.length, 'examples,', group.filter(r => r.status === 'draw').length,
            'draws,', group.filter(r => r.match).length, 'matches');
    }
}

export function report(root, env, rows) {
    writeFileSync(join(root,'results.json'),JSON.stringify({env,rows},null,2));
    const template = read(join(import.meta.dirname,'audit.html'));
    const embedded = JSON.stringify({env,rows}).replaceAll('<','\\u003c');
    writeFileSync(join(root,'index.html'),template.replace('/*DATA*/',()=>embedded));
    const fields = ['name','group','mode','excluded','expected','change','status','match','percent','flat','reason','site',
        'statement','detail','warnings','adapters','external','gl','gpu','deviceError'];
    const quote = v => '"'+String(v??'').replaceAll('"','""')+'"';
    writeFileSync(join(root,'matrix.csv'),[fields.join(','),...rows.map(r=>fields.map(k=>quote(r[k])).join(','))].join('\r\n'));
}
