// A newly working example must never offset a different example's regression.
export function outcome(row) {
    if (row.status !== 'draw' || row.mode === 'stock') return row.status;
    return row.flat ? 'flat' : row.match ? 'match' : 'draw';
}

const levels = { timeout: 0, error: 0, 'no draw': 0, flat: 1, draw: 2, match: 3 };

export function compare(baseline, names, rows) {
    const regressions = [], improvements = [];
    const remaining = new Set(names.flatMap(name => ['stock/' + name, 'adapted/' + name]));
    if (!remaining.size) throw Error('Empty selection');
    for (const row of rows) {
        const key = row.mode + '/' + row.name;
        if (!remaining.delete(key)) throw Error('Duplicate or unexpected result ' + key);
        const before = baseline.cases[row.name][row.mode];
        const after = outcome(row);
        if (!Object.hasOwn(levels, before)) throw Error('Invalid baseline for ' + key);
        row.expected = before;
        row.change = 'unchanged';
        const detail = key + ' ' + before + ' → ' + after;
        if (row.deviceError || !Object.hasOwn(levels, after) ||
            (after === 'timeout' && before !== 'timeout') || levels[after] < levels[before]) {
            row.change = 'regression';
            regressions.push(row.deviceError ? key + ' WebGPU device error' : detail);
        } else if (levels[after] > levels[before]) {
            row.change = 'improvement';
            improvements.push(detail);
        }
    }
    if (remaining.size) throw Error('Missing results for ' + [...remaining].join(', '));
    return { regressions, improvements };
}
