import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { compare, outcome } from './regression.mjs';

const baseline = { cases: { a: { stock: 'draw', adapted: 'match' }, b: { stock: 'error', adapted: 'timeout' } } };
const stock = { name: 'a', mode: 'stock', status: 'draw' };
const adapted = { name: 'a', mode: 'adapted', status: 'draw', match: true };

test('the r188 baseline preserves both runs from PR #127', () => {
    const saved = JSON.parse(readFileSync(new URL('./baseline.json', import.meta.url), 'utf8'));
    const cases = Object.values(saved.cases);
    assert.equal(cases.length, 620);
    assert.equal(cases.filter(r => r.stock === 'draw').length, 46);
    assert.equal(cases.filter(r => ['draw', 'match', 'flat'].includes(r.adapted)).length, 344);
    assert.equal(cases.filter(r => r.adapted === 'match').length, 202);
    for (const [name, expected] of Object.entries(saved.cases)) {
        const rows = ['stock', 'adapted'].map(mode => {
            const status = expected[mode];
            return { name, mode, status: ['match', 'flat'].includes(status) ? 'draw' : status,
                match: status === 'match', flat: status === 'flat' };
        });
        assert.deepEqual(compare(saved, [name], rows), { regressions: [], improvements: [] });
    }
});

test('compare individual examples even when both totals stay the same', () => {
    const rows = [{ ...stock, status: 'error' }, { ...adapted, match: false },
        { ...stock, name: 'b' }, { ...adapted, name: 'b' }];
    const changes = compare(baseline, ['a', 'b'], rows);
    assert.deepEqual(changes.regressions, ['stock/a draw → error', 'adapted/a match → draw']);
    assert.deepEqual(changes.improvements, ['stock/b error → draw', 'adapted/b timeout → match']);
});

test('only adapted images gate visual matches and flat frames', () => {
    assert.equal(outcome({ ...stock, match: true }), 'draw');
    assert.equal(outcome({ ...stock, flat: true }), 'draw');
    assert.equal(outcome({ ...adapted, flat: true }), 'flat');
    const before = { cases: { a: { stock: 'draw', adapted: 'draw' } } };
    const changes = compare(before, ['a'], [stock, { ...adapted, flat: true }]);
    assert.deepEqual(changes.regressions, ['adapted/a draw → flat']);
});

test('operational and WebGPU failures are visible even for unsupported examples', () => {
    const knownTimeout = { name: 'b', mode: 'adapted', status: 'timeout' };
    const check = r => compare(baseline, ['b'], [{ ...stock, name: 'b', ...r }, knownTimeout]).regressions;
    assert.deepEqual(check({ status: 'error' }), []);
    for (const status of ['timeout', 'crash', 'process error', 'capture error', 'harness error'])
        assert.equal(check({ status }).length, 1);
    assert.equal(check({ status: 'error', deviceError: true }).length, 1);
});

test('partial, duplicate and unexpected results cannot pass', () => {
    assert.throws(() => compare(baseline, [], []), /Empty/);
    assert.throws(() => compare(baseline, ['a'], [stock]), /Missing/);
    assert.throws(() => compare(baseline, ['a'], [stock, stock]), /Duplicate/);
    assert.throws(() => compare(baseline, ['a'], [{ ...stock, name: 'b' }]), /unexpected/);
});
