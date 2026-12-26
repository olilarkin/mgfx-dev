import assert from 'node:assert/strict';
import test from 'node:test';
import { action, advance, goal, newGame, waterline } from './game.js';
import { createSound } from './sound.js';

function frame(game, direction = 0) {
    const hits = [];
    advance(game, 1 / 60, direction, 240, kind => hits.push(kind), () => 0.5);
    return hits;
}

function collide(game, kind, x = game.x) {
    game.drops.push({kind, x, y: waterline - 1, speed: 100});
    return frame(game);
}

test('a final collision reports the round outcome to the effects callback', () => {
    for (const [kind, phase] of [['star', 'won'], ['mine', 'lost']]) {
        const game = newGame();
        action(game);
        game.score = goal - 1;
        game.lives = 1;
        game.drops.push({kind, x: 0, y: waterline - 1, speed: 100});
        const cues = [];
        advance(game, 1 / 60, 0, 240, () => cues.push(game.phase));
        assert.deepEqual(cues, [phase]);
    }
});

test('gameplay cues are safe without Web Audio', () => {
    const sound = createSound(false);
    assert.equal(sound.available, false);
    sound.play('start');
    sound.play('star', 0.75);
    sound.play('lost', -0.5);
});

test('ready and paused games wait for input, steering stays on screen', () => {
    const game = newGame();
    frame(game, 1);
    assert.deepEqual(game, newGame());
    action(game);
    for (let i = 0; i < 90; i++) frame(game, 1);
    assert.equal(game.x, 204);
    game.phase = 'paused';
    const paused = structuredClone(game);
    frame(game, -1);
    assert.deepEqual(game, paused);
    action(game);
    game.target = -999;
    for (let i = 0; i < 90; i++) frame(game);
    assert.equal(game.x, -204);
});

test('catching stars wins, missing one makes a splash, restart clears the round', () => {
    const game = newGame();
    action(game);
    assert.deepEqual(collide(game, 'star', 120), ['splash']);
    assert.equal(game.score, 0);
    for (let i = 0; i < goal; i++) assert.deepEqual(collide(game, 'star'), ['star']);
    assert.equal(game.phase, 'won');
    action(game);
    assert.deepEqual(game, {...newGame(), phase: 'playing'});
});

test('mine hits have a grace period, three hits end the round', () => {
    const game = newGame();
    action(game);
    for (let i = 2; i >= 0; i--) {
        assert.deepEqual(collide(game, 'mine'), ['mine']);
        assert.equal(game.lives, i);
        if (i) {
            assert.deepEqual(collide(game, 'mine'), []);
            assert.equal(game.lives, i);
            for (let j = 0; j < 80; j++) frame(game);
        }
    }
    assert.equal(game.phase, 'lost');
    action(game);
    assert.equal(game.lives, 3);
});
