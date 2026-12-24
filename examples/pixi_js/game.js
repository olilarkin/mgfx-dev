// Positions are in the artwork's pixels, relative to the middle of the sea.
export const goal = 20;
export const waterline = 244;

export function newGame() {
    return {phase: 'ready', x: 0, target: 0, lives: 3, score: 0,
            cooldown: 0, nextDrop: 0, drops: []};
}

export function action(game) {
    if (game.phase === 'playing') return;
    if (game.phase !== 'paused') Object.assign(game, newGame());
    game.phase = 'playing';
}

// The same simulation runs in the Pixi ticker and the display-free tests.
export function advance(game, dt, direction, halfWidth, onHit, random = Math.random) {
    if (game.phase !== 'playing') return;
    const edge = halfWidth - 36;
    const clamp = x => Math.max(-edge, Math.min(edge, x));
    if (direction) game.target = game.x + direction * 230 * dt;
    game.target = clamp(game.target);
    const travel = Math.min(Math.abs(game.target - game.x), 320 * dt);
    game.x = clamp(game.x + Math.sign(game.target - game.x) * travel);
    game.cooldown = Math.max(0, game.cooldown - dt);

    const progress = game.score / goal;
    game.nextDrop -= dt;
    if (game.nextDrop <= 0) {
        // Always offer a reachable first star. Space out hazards at the start.
        const first = !game.drops.length && !game.score;
        const mine = !first && random() < 0.28 + progress * 0.14;
        const x = first ? game.x : (2 * random() - 1) * edge;
        game.drops.push({kind: mine ? 'mine' : 'star', x, y: -12,
                         speed: 82 + progress * 54 + random() * 15});
        game.nextDrop += 0.84 - progress * 0.38;
    }
    for (let i = game.drops.length - 1; i >= 0; --i) {
        const drop = game.drops[i];
        drop.y += dt * drop.speed;
        const dx = Math.abs(game.x - drop.x);
        // A forgiving sail for collecting, a smaller hull for taking damage.
        const mine = drop.kind === 'mine';
        const hit = dx <= (mine ? 25 : 35) && drop.y >= waterline - (mine ? 16 : 39);
        if (!hit && drop.y < waterline) continue;
        game.drops.splice(i, 1);
        if (!hit) {
            onHit('splash', drop);
        } else if (!mine) {
            if (++game.score === goal) game.phase = 'won';
            onHit('star', drop);
        } else if (game.cooldown === 0) {
            game.cooldown = 1.3;
            if (--game.lives === 0) game.phase = 'lost';
            onHit('mine', drop);
        }
        if (game.phase !== 'playing') break;
    }
}
