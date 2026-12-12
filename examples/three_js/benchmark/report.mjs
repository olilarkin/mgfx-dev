import { Jimp } from 'jimp';
import pixelmatch from 'pixelmatch';
import { writeFileSync, existsSync } from 'node:fs';
import { join } from 'node:path';

export async function compare(dir) {
    const expected = join(dir, 'expected.jpg');
    if (!existsSync(expected)) return {status: 'missing reference'};
    const width = 400, height = 250;
    const image = await Jimp.read(join(dir, 'capture.png'));
    const ref = await Jimp.read(expected);
    if (image.width !== width * 2 || image.height !== height * 2 ||
        ref.width !== width || ref.height !== height)
        throw Error('Expected 800x500 native and 400x250 reference images');
    // SDL presents an opaque surface. Its alpha can be zero even where the
    // displayed RGB is correct. Compare displayed RGB, as in a page capture.
    for (let i = 3; i < image.bitmap.data.length; i += 4) image.bitmap.data[i] = 255;
    image.scale(0.5);
    const diff = image.clone();
    const count = pixelmatch(ref.bitmap.data, image.bitmap.data, diff.bitmap.data, width, height,
        {threshold: 0.1, alpha: 0.2});
    const percent = 100 * count / (width * height);
    await image.write(join(dir, 'actual.png'));
    await diff.write(join(dir, 'diff.png'));
    return {status: percent < 0.3 ? 'pass' : 'mismatch', percent, detail: percent.toFixed(3) + '% different'};
}

const escape = s => String(s || '').replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;');
export function report(output, rows, strict, selected) {
    const mode = strict ? 'No panel adapters' : 'Headless UI adapters';
    const stats = group => {
        const counts = {};
        for (const row of group) counts[row.status] = (counts[row.status] || 0) + 1;
        return {total: group.length, passRate: group.length ? (counts.pass || 0) / group.length : null, counts};
    };
    const summary = {official: stats(rows.filter(r => !r.excluded)), extendedOnly: stats(rows.filter(r => r.excluded)), combined: stats(rows)};
    writeFileSync(join(output, 'results.json'), JSON.stringify({revision: 'r180', mode, selected, summary, rows}, null, 2));
    const frequent = new Map();
    for (const r of rows) {
        if (!r.status.endsWith('error')) continue;
        const message = r.detail.replace(/^\[JS Error\] (Uncaught \(in promise\) )?/, '');
        frequent.set(message, (frequent.get(message) || 0) + 1);
    }
    const issues = [...frequent].sort((a,b) => b[1] - a[1]).slice(0, 8)
        .map(([msg,n]) => '<li>' + n + ' × ' + escape(msg) + '</li>');
    const sections = Object.entries(summary).filter(([,s]) => s.total).map(([name,s]) =>
        '<p><b>' + name + '</b> · ' + (s.passRate * 100).toFixed(1) + '% passed of ' + s.total + ' · ' +
        Object.entries(s.counts).map(([key,n]) => n + ' ' + key).join(' · ') + '</p>');
    const table = rows.map(r => {
        const link = file => r.name + '/' + file;
        const moduleLink = existsSync(join(output, link('module.js'))) ?
            ' · <a href="' + link('module.js') + '">module</a>' : '';
        const img = file => file && existsSync(join(output, link(file))) ?
            '<a href="' + link(file) + '"><img loading="lazy" src="' + link(file) + '"></a>' : '';
        const measured = r.percent !== undefined;
        return '<tr data-status="' + r.status + '" data-group="' + (r.excluded ? 'extended' : 'official') + '"><td><a href="' + link('native.log') + '">' + r.name + '</a>' + moduleLink +
            (r.excluded ? ' (extended)' : '') + '<h3>' + r.status + '</h3>' + escape(r.detail) +
            '<br><small>' + escape(r.adapters.join(', ')) + '</small></td><td>' + img('expected.jpg') +
            '</td><td>' + img(measured ? 'actual.png' : 'capture.png') + '</td><td>' + img(measured && 'diff.png') + '</td></tr>';
    });
    writeFileSync(join(output, 'index.html'), `<!doctype html><meta charset="utf-8"><title>MGFX · Three.js r180</title>
<style>body{background:#121722;color:#e3e9f4;font:15px system-ui;margin:2em}a{color:#7edbef}
table{width:100%;table-layout:fixed}td,th{padding:10px;text-align:left;overflow-wrap:anywhere;border-bottom:1px solid #364153}
img{width:100%}input,select{padding:.5em;margin-right:.5em;background:#232f41;color:white;border:1px solid #536984}
tr[data-status=pass] h3{color:#8ce4a6}tr[data-status=mismatch] h3{color:#ffcd83}th{position:sticky;top:0;background:#232f41}h3{margin:.5em 0}small{color:#a7b5cf}</style>
<h1>MGFX · Three.js r180 · ${rows.length}/${selected}</h1><p>${mode} · Pixelmatch threshold 0.1 · Pass below 0.3% different pixels</p>
${sections.join('')}<p>Extended cases are excluded by upstream. Select a case for the native log or an image for full size.</p>
<details><summary>Most frequent first errors</summary><ol>${issues.join('')}</ol></details><br>
<input id="query" placeholder="Search examples or errors">
<select id="group"><option value="">All cases</option><option>official</option><option>extended</option></select>
<select id="status"><option value="">All results</option>${Object.keys(summary.combined.counts).map(k => '<option>' + k + '</option>').join('')}</select>
<span id="count"></span>
<table><thead><tr><th>Example</th><th>Upstream</th><th>Native</th><th>Difference</th></tr></thead><tbody>${table.join('')}</tbody></table>
<script>
const query = document.querySelector('#query');
const group = document.querySelector('#group');
const statusFilter = document.querySelector('#status');
function filter() {
    let count = 0;
    for (const row of document.querySelectorAll('tbody tr')) {
        row.hidden = (group.value && row.dataset.group !== group.value) ||
            (statusFilter.value && row.dataset.status !== statusFilter.value) ||
            !row.textContent.toLowerCase().includes(query.value.toLowerCase());
        if (!row.hidden) count++;
    }
    document.querySelector('#count').textContent = count + ' shown';
}
document.addEventListener('input', filter);
filter();
</script>`);
    return summary;
}
