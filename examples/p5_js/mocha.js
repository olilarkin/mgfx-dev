// Use p5's browser test helpers with a console reporter in the native host.
window.IS_TESTING_MINIFIED_VERSION = true;
window.Modernizr = { webgl: false };
mocha.setup({
    ui: 'tdd',
    timeout: 2000,
    reporter: function(runner) {
        runner.on('test', test => console.log('TEST', test.fullTitle()));
        runner.on('fail', (test, err) => console.log('FAIL', test.fullTitle(), err.message, err.stack));
        runner.on('end', () => console.log('RESULT', JSON.stringify(runner.stats)));
    }
});
const afterEach = teardown, beforeEach = setup;
function require(name) {
    if (name === 'chai') return chai;
    throw new Error('Unsupported test dependency ' + name);
}
