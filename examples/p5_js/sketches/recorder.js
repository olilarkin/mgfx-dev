// Run with --p5-sound. Only open the microphone after an explicit click.
// The take stays in memory. The microphone is never routed to the speakers.
let mic, recorder, take, started, status = 'ready', detail = 'Click to record up to 5 seconds';
let levels = [];

function setup() {
    createCanvas(720, 340);
    textFont('monospace');
    mic = new p5.AudioIn();
    recorder = new p5.SoundRecorder();
    take = new p5.SoundFile();
    take.onended(() => {
        status = 'recorded';
        detail = 'Click to play     /     R to record again';
    });
}

function fail(error) {
    mic.stop();
    status = 'ready';
    detail = String(error) + '  /  Click to retry';
}

function begin() {
    status = 'opening';
    detail = 'Opening microphone...';
    userStartAudio().then(() => mic.start(() => {
        levels = [];
        recorder.setInput(mic);
        started = getAudioContext().currentTime;
        status = 'recording';
        detail = 'Click to stop';
        recorder.record(take, 5, () => {
            mic.stop();
            status = 'recorded';
            detail = 'Click to play     /     R to record again';
        });
    }, fail)).catch(fail);
}

function mousePressed() {
    if (status === 'ready') begin();
    else if (status === 'recording' && getAudioContext().currentTime - started > 0.1) {
        status = 'finishing';
        detail = 'Finishing take...';
        recorder.stop();
    } else if (status === 'recorded') {
        status = 'playing';
        detail = 'Playing the last take';
        take.play();
    }
}

function keyPressed() {
    if (key.toLowerCase() === 'r' && status === 'recorded') begin();
}

function draw() {
    background('#101822');
    noStroke();
    fill('#e5f1ed');
    textSize(20);
    text('LABSOUND   /   ' + status.toUpperCase(), 30, 42);
    const live = status === 'recording';
    const elapsed = live ? getAudioContext().currentTime - started :
        status === 'playing' ? take.currentTime() : take.buffer ? take.duration() : 0;
    if (live) {
        const index = min(219, floor(elapsed * 44));
        levels[index] = max(levels[index] || 0, mic.getLevel());
    }
    const accent = live ? '#ff896d' : '#71edbf';
    fill(accent);
    text(elapsed.toFixed(1) + ' s', 615, 42);
    for (let i = 0; i < 220; i++) {
        const h = min(92, 1 + (levels[i] || 0) * 420);
        fill(i < elapsed * 44 ? accent : '#425563');
        rect(30 + 3*i, 165 - h, 2, h*2);
    }
    fill('#a9bfcd');
    textSize(15);
    text(detail, 30, 300);
}
