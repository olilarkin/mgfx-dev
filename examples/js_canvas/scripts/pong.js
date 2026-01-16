// Pong Game for mgfx

// Load sound effects
const sounds = {
    paddleHit: Audio.load('sounds/hop.wav'),
    wallBounce: Audio.load('sounds/splash.wav'),
    score: Audio.load('sounds/death.wav')
};

// Game state
const state = {
    // Paddle settings
    paddleWidth: 15,
    paddleHeight: 100,
    paddleSpeed: 8,

    // Ball settings
    ballSize: 15,
    ballSpeedX: 6,
    ballSpeedY: 4,

    // Positions
    leftPaddle: { y: 0 },
    rightPaddle: { y: 0 },
    ball: { x: 0, y: 0, vx: 0, vy: 0 },

    // Scores
    leftScore: 0,
    rightScore: 0,

    // AI settings
    aiSpeed: 5,
    aiReactionZone: 0.6, // AI only reacts when ball is in this portion of screen

    // Input
    keys: {}
};

// Initialize positions
function init() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    state.leftPaddle.y = h / 2 - state.paddleHeight / 2;
    state.rightPaddle.y = h / 2 - state.paddleHeight / 2;

    resetBall();
}

function resetBall() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    state.ball.x = w / 2;
    state.ball.y = h / 2;

    // Random direction
    state.ball.vx = state.ballSpeedX * (Math.random() > 0.5 ? 1 : -1);
    state.ball.vy = state.ballSpeedY * (Math.random() - 0.5) * 2;
}

// Input handling
canvas.addEventListener('keydown', (e) => {
    state.keys[e.key] = true;
});

canvas.addEventListener('keyup', (e) => {
    state.keys[e.key] = false;
});

function update() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    // Left paddle controls (W/S)
    if (state.keys['w'] || state.keys['W']) {
        state.leftPaddle.y -= state.paddleSpeed;
    }
    if (state.keys['s'] || state.keys['S']) {
        state.leftPaddle.y += state.paddleSpeed;
    }

    // AI controls right paddle
    if (state.ball.vx > 0 && state.ball.x > w * (1 - state.aiReactionZone)) {
        // Ball is coming towards AI - track it
        const paddleCenter = state.rightPaddle.y + state.paddleHeight / 2;
        const ballCenter = state.ball.y + state.ballSize / 2;
        const diff = ballCenter - paddleCenter;

        // Add some imperfection to make AI beatable
        if (Math.abs(diff) > state.paddleHeight * 0.2) {
            if (diff > 0) {
                state.rightPaddle.y += state.aiSpeed;
            } else {
                state.rightPaddle.y -= state.aiSpeed;
            }
        }
    } else if (state.ball.vx < 0) {
        // Ball going away - drift towards center
        const paddleCenter = state.rightPaddle.y + state.paddleHeight / 2;
        const screenCenter = h / 2;
        if (Math.abs(paddleCenter - screenCenter) > 10) {
            if (paddleCenter < screenCenter) {
                state.rightPaddle.y += state.aiSpeed * 0.3;
            } else {
                state.rightPaddle.y -= state.aiSpeed * 0.3;
            }
        }
    }

    // Clamp paddles to screen
    state.leftPaddle.y = Math.max(0, Math.min(h - state.paddleHeight, state.leftPaddle.y));
    state.rightPaddle.y = Math.max(0, Math.min(h - state.paddleHeight, state.rightPaddle.y));

    // Move ball
    state.ball.x += state.ball.vx;
    state.ball.y += state.ball.vy;

    // Ball collision with top/bottom
    if (state.ball.y <= 0 || state.ball.y >= h - state.ballSize) {
        state.ball.vy *= -1;
        state.ball.y = Math.max(0, Math.min(h - state.ballSize, state.ball.y));
        sounds.wallBounce.play(0.3);
    }

    // Ball collision with left paddle
    if (state.ball.x <= 30 + state.paddleWidth &&
        state.ball.y + state.ballSize >= state.leftPaddle.y &&
        state.ball.y <= state.leftPaddle.y + state.paddleHeight &&
        state.ball.vx < 0) {
        state.ball.vx *= -1.1; // Speed up slightly
        state.ball.x = 30 + state.paddleWidth;

        // Adjust angle based on where ball hits paddle
        const hitPos = (state.ball.y - state.leftPaddle.y) / state.paddleHeight;
        state.ball.vy = (hitPos - 0.5) * 10;
        sounds.paddleHit.play(0.5);
    }

    // Ball collision with right paddle
    if (state.ball.x >= w - 30 - state.paddleWidth - state.ballSize &&
        state.ball.y + state.ballSize >= state.rightPaddle.y &&
        state.ball.y <= state.rightPaddle.y + state.paddleHeight &&
        state.ball.vx > 0) {
        state.ball.vx *= -1.1; // Speed up slightly
        state.ball.x = w - 30 - state.paddleWidth - state.ballSize;

        // Adjust angle based on where ball hits paddle
        const hitPos = (state.ball.y - state.rightPaddle.y) / state.paddleHeight;
        state.ball.vy = (hitPos - 0.5) * 10;
        sounds.paddleHit.play(0.5);
    }

    // Cap ball speed
    state.ball.vx = Math.max(-15, Math.min(15, state.ball.vx));
    state.ball.vy = Math.max(-10, Math.min(10, state.ball.vy));

    // Scoring
    if (state.ball.x < 0) {
        state.rightScore++;
        sounds.score.play(0.6);
        resetBall();
    }
    if (state.ball.x > w) {
        state.leftScore++;
        sounds.score.play(0.6);
        resetBall();
    }
}

function draw(timestamp) {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    // Clear screen
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, w, h);

    // Draw center line
    ctx.strokeStyle = '#444';
    ctx.lineWidth = 4;
    ctx.setLineDash([20, 15]);
    ctx.beginPath();
    ctx.moveTo(w / 2, 0);
    ctx.lineTo(w / 2, h);
    ctx.stroke();
    ctx.setLineDash([]);

    // Draw paddles
    ctx.fillStyle = '#4ECDC4';
    ctx.fillRect(30, state.leftPaddle.y, state.paddleWidth, state.paddleHeight);

    ctx.fillStyle = '#FF6B6B';
    ctx.fillRect(w - 30 - state.paddleWidth, state.rightPaddle.y, state.paddleWidth, state.paddleHeight);

    // Draw ball
    ctx.fillStyle = '#FFFFFF';
    ctx.fillRect(state.ball.x, state.ball.y, state.ballSize, state.ballSize);

    // Draw scores
    ctx.font = 'bold 64px monospace';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText(state.leftScore.toString(), w / 4, 80);
    ctx.fillStyle = '#FF6B6B';
    ctx.fillText(state.rightScore.toString(), 3 * w / 4, 80);

    // Draw controls hint
    ctx.font = '16px monospace';
    ctx.fillStyle = '#666';
    ctx.textAlign = 'left';
    ctx.fillText('W/S to move', 30, h - 20);
    ctx.textAlign = 'right';
    ctx.fillText('CPU', w - 60, h - 20);

    // Update and loop
    update();
    requestAnimationFrame(draw);
}

// Start the game
init();
requestAnimationFrame(draw);
