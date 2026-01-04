// Breakout Game - MGFX JavaScript Canvas Demo
// Classic brick-breaker game showcasing Canvas2D API

// Game constants
const PADDLE_WIDTH = 100;
const PADDLE_HEIGHT = 15;
const PADDLE_SPEED = 12;
const BALL_RADIUS = 8;
const BALL_SPEED = 7;
const BRICK_ROWS = 6;
const BRICK_COLS = 10;
const BRICK_HEIGHT = 25;
const BRICK_PADDING = 5;
const BRICK_TOP_OFFSET = 80;

// Colors for brick rows (rainbow gradient)
const BRICK_COLORS = [
    '#FF6B6B', // Red
    '#FF9F43', // Orange
    '#FECA57', // Yellow
    '#48DBFB', // Cyan
    '#5F27CD', // Purple
    '#FF6B9D', // Pink
];

// Game state
let gameWidth, gameHeight;
let paddleX;
let ballX, ballY, ballDX, ballDY;
let bricks = [];
let score = 0;
let lives = 3;
let gameOver = false;
let gameWon = false;
let paused = true;
let leftPressed = false;
let rightPressed = false;

// Initialize game
function initGame() {
    gameWidth = ctx.canvas.width;
    gameHeight = ctx.canvas.height;

    // Calculate brick dimensions based on canvas width
    const brickWidth = (gameWidth - BRICK_PADDING * (BRICK_COLS + 1)) / BRICK_COLS;

    // Initialize paddle
    paddleX = (gameWidth - PADDLE_WIDTH) / 2;

    // Initialize ball
    resetBall();

    // Initialize bricks
    bricks = [];
    for (let row = 0; row < BRICK_ROWS; row++) {
        bricks[row] = [];
        for (let col = 0; col < BRICK_COLS; col++) {
            bricks[row][col] = {
                x: col * (brickWidth + BRICK_PADDING) + BRICK_PADDING,
                y: row * (BRICK_HEIGHT + BRICK_PADDING) + BRICK_TOP_OFFSET,
                width: brickWidth,
                height: BRICK_HEIGHT,
                alive: true,
                color: BRICK_COLORS[row % BRICK_COLORS.length]
            };
        }
    }

    score = 0;
    lives = 3;
    gameOver = false;
    gameWon = false;
    paused = true;
}

function resetBall() {
    ballX = gameWidth / 2;
    ballY = gameHeight - 100;
    // Random angle between -45 and 45 degrees upward
    const angle = (Math.random() - 0.5) * Math.PI / 2 - Math.PI / 2;
    ballDX = Math.cos(angle) * BALL_SPEED;
    ballDY = Math.sin(angle) * BALL_SPEED;
}

// Update game logic
function update() {
    if (paused || gameOver || gameWon) return;

    // Move paddle
    if (leftPressed && paddleX > 0) {
        paddleX -= PADDLE_SPEED;
    }
    if (rightPressed && paddleX < gameWidth - PADDLE_WIDTH) {
        paddleX += PADDLE_SPEED;
    }

    // Move ball
    ballX += ballDX;
    ballY += ballDY;

    // Wall collisions
    if (ballX - BALL_RADIUS < 0 || ballX + BALL_RADIUS > gameWidth) {
        ballDX = -ballDX;
        ballX = Math.max(BALL_RADIUS, Math.min(gameWidth - BALL_RADIUS, ballX));
    }
    if (ballY - BALL_RADIUS < 0) {
        ballDY = -ballDY;
        ballY = BALL_RADIUS;
    }

    // Bottom - lose life
    if (ballY + BALL_RADIUS > gameHeight) {
        lives--;
        if (lives <= 0) {
            gameOver = true;
        } else {
            resetBall();
            paused = true;
        }
    }

    // Paddle collision
    if (ballY + BALL_RADIUS > gameHeight - PADDLE_HEIGHT - 10 &&
        ballY + BALL_RADIUS < gameHeight - 10 &&
        ballX > paddleX && ballX < paddleX + PADDLE_WIDTH) {

        // Calculate bounce angle based on where ball hit paddle
        const hitPos = (ballX - paddleX) / PADDLE_WIDTH; // 0 to 1
        const angle = (hitPos - 0.5) * Math.PI * 0.7 - Math.PI / 2; // -80 to 80 degrees upward
        const speed = Math.sqrt(ballDX * ballDX + ballDY * ballDY);
        ballDX = Math.cos(angle) * speed;
        ballDY = Math.sin(angle) * speed;
        ballY = gameHeight - PADDLE_HEIGHT - 10 - BALL_RADIUS;
    }

    // Brick collisions
    let bricksRemaining = 0;
    for (let row = 0; row < BRICK_ROWS; row++) {
        for (let col = 0; col < BRICK_COLS; col++) {
            const brick = bricks[row][col];
            if (!brick.alive) continue;
            bricksRemaining++;

            if (ballX + BALL_RADIUS > brick.x &&
                ballX - BALL_RADIUS < brick.x + brick.width &&
                ballY + BALL_RADIUS > brick.y &&
                ballY - BALL_RADIUS < brick.y + brick.height) {

                brick.alive = false;
                score += 10 * (BRICK_ROWS - row); // More points for higher bricks

                // Determine collision side
                const overlapLeft = ballX + BALL_RADIUS - brick.x;
                const overlapRight = brick.x + brick.width - (ballX - BALL_RADIUS);
                const overlapTop = ballY + BALL_RADIUS - brick.y;
                const overlapBottom = brick.y + brick.height - (ballY - BALL_RADIUS);

                const minOverlapX = Math.min(overlapLeft, overlapRight);
                const minOverlapY = Math.min(overlapTop, overlapBottom);

                if (minOverlapX < minOverlapY) {
                    ballDX = -ballDX;
                } else {
                    ballDY = -ballDY;
                }
            }
        }
    }

    if (bricksRemaining === 0) {
        gameWon = true;
    }
}

// Draw everything
function draw() {
    // Background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, gameWidth, gameHeight);

    // Draw grid effect
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.03)';
    ctx.lineWidth = 1;
    for (let x = 0; x < gameWidth; x += 40) {
        ctx.beginPath();
        ctx.moveTo(x, 0);
        ctx.lineTo(x, gameHeight);
        ctx.stroke();
    }
    for (let y = 0; y < gameHeight; y += 40) {
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(gameWidth, y);
        ctx.stroke();
    }

    // Draw bricks
    for (let row = 0; row < BRICK_ROWS; row++) {
        for (let col = 0; col < BRICK_COLS; col++) {
            const brick = bricks[row][col];
            if (!brick.alive) continue;

            // Brick shadow
            ctx.fillStyle = 'rgba(0, 0, 0, 0.3)';
            ctx.fillRect(brick.x + 3, brick.y + 3, brick.width, brick.height);

            // Brick body
            ctx.fillStyle = brick.color;
            ctx.fillRect(brick.x, brick.y, brick.width, brick.height);

            // Brick highlight
            ctx.fillStyle = 'rgba(255, 255, 255, 0.3)';
            ctx.fillRect(brick.x, brick.y, brick.width, 4);
            ctx.fillRect(brick.x, brick.y, 4, brick.height);
        }
    }

    // Draw paddle
    const paddleY = gameHeight - PADDLE_HEIGHT - 10;
    const paddleGradient = ctx.createLinearGradient(paddleX, paddleY, paddleX, paddleY + PADDLE_HEIGHT);
    paddleGradient.addColorStop(0, '#4ECDC4');
    paddleGradient.addColorStop(1, '#2E8B8B');
    ctx.fillStyle = paddleGradient;
    ctx.beginPath();
    ctx.roundRect(paddleX, paddleY, PADDLE_WIDTH, PADDLE_HEIGHT, 5);
    ctx.fill();

    // Paddle highlight
    ctx.fillStyle = 'rgba(255, 255, 255, 0.4)';
    ctx.beginPath();
    ctx.roundRect(paddleX + 2, paddleY + 2, PADDLE_WIDTH - 4, 4, 2);
    ctx.fill();

    // Draw ball
    ctx.beginPath();
    ctx.arc(ballX, ballY, BALL_RADIUS, 0, Math.PI * 2);
    ctx.fillStyle = '#FFFFFF';
    ctx.fill();

    // Ball glow
    ctx.shadowColor = '#4ECDC4';
    ctx.shadowBlur = 15;
    ctx.fill();
    ctx.shadowBlur = 0;

    // Ball highlight
    ctx.beginPath();
    ctx.arc(ballX - 2, ballY - 2, BALL_RADIUS / 3, 0, Math.PI * 2);
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fill();

    // Draw UI
    ctx.font = 'bold 24px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText('Score: ' + score, 20, 40);

    ctx.textAlign = 'right';
    // Draw hearts for lives
    ctx.fillStyle = '#FF6B6B';
    for (let i = 0; i < lives; i++) {
        const heartX = gameWidth - 30 - i * 30;
        drawHeart(heartX, 30, 12);
    }

    // Draw messages
    if (paused && !gameOver && !gameWon) {
        drawOverlay('BREAKOUT', 'Click or press SPACE to start', '#4ECDC4');
        ctx.font = '16px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
        ctx.fillText('Move mouse or use arrow keys to control paddle', gameWidth / 2, gameHeight / 2 + 60);
        ctx.fillText('Press R to reload script', gameWidth / 2, gameHeight / 2 + 85);
    }

    if (gameOver) {
        drawOverlay('GAME OVER', 'Final Score: ' + score + '  |  Press R to restart', '#FF6B6B');
    }

    if (gameWon) {
        drawOverlay('YOU WIN!', 'Score: ' + score + '  |  Press R to play again', '#48DBFB');
    }
}

function drawHeart(x, y, size) {
    ctx.beginPath();
    ctx.moveTo(x, y + size / 4);
    ctx.bezierCurveTo(x, y, x - size / 2, y, x - size / 2, y + size / 4);
    ctx.bezierCurveTo(x - size / 2, y + size / 2, x, y + size * 0.75, x, y + size);
    ctx.bezierCurveTo(x, y + size * 0.75, x + size / 2, y + size / 2, x + size / 2, y + size / 4);
    ctx.bezierCurveTo(x + size / 2, y, x, y, x, y + size / 4);
    ctx.fill();
}

function drawOverlay(title, subtitle, color) {
    // Darken background
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, 0, gameWidth, gameHeight);

    // Title
    ctx.font = 'bold 64px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = color;
    ctx.fillText(title, gameWidth / 2, gameHeight / 2 - 20);

    // Subtitle
    ctx.font = '20px sans-serif';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText(subtitle, gameWidth / 2, gameHeight / 2 + 30);
}

// Game loop
function gameLoop(timestamp) {
    // Reinitialize if canvas size changed
    if (ctx.canvas.width !== gameWidth || ctx.canvas.height !== gameHeight) {
        initGame();
    }

    update();
    draw();
    requestAnimationFrame(gameLoop);
}

// Event handlers
canvas.addEventListener('keydown', (event) => {
    const key = event.key.toLowerCase();
    if (key === 'arrowleft' || key === 'a') {
        leftPressed = true;
    }
    if (key === 'arrowright' || key === 'd') {
        rightPressed = true;
    }
    if (key === ' ') {
        if (!gameOver && !gameWon) {
            paused = false;
        }
    }
});

canvas.addEventListener('keyup', (event) => {
    const key = event.key.toLowerCase();
    if (key === 'arrowleft' || key === 'a') {
        leftPressed = false;
    }
    if (key === 'arrowright' || key === 'd') {
        rightPressed = false;
    }
});

// Mouse control
canvas.addEventListener('mousemove', (event) => {
    const relativeX = event.clientX;
    if (relativeX > PADDLE_WIDTH / 2 && relativeX < gameWidth - PADDLE_WIDTH / 2) {
        paddleX = relativeX - PADDLE_WIDTH / 2;
    }
});

canvas.addEventListener('click', () => {
    if (gameOver || gameWon) {
        initGame();
        paused = false;
    } else if (paused) {
        paused = false;
    }
});

// Start game
console.log('Breakout game starting...');
initGame();
requestAnimationFrame(gameLoop);
