// Flappy Bird with Ableton Logo Collection
// Press SPACE or click to flap!

// ============================================================================
// CONSTANTS & CONFIG
// ============================================================================
// Design resolution - game is authored for this size
const DESIGN_WIDTH = 800;
const DESIGN_HEIGHT = 600;

// Use design dimensions for game logic
const WIDTH = DESIGN_WIDTH;
const HEIGHT = DESIGN_HEIGHT;

// Colors - Ableton-inspired palette
const BG_COLOR = '#1a1a1a';
const BIRD_COLOR = '#FF6B35';
const PIPE_COLOR = '#2d2d2d';
const PIPE_HIGHLIGHT = '#3d3d3d';
const ABLETON_ORANGE = '#FF5500';
const GROUND_COLOR = '#333333';
const TEXT_COLOR = '#FFFFFF';

// Physics
const GRAVITY = 0.45;
const FLAP_STRENGTH = -9;
const PIPE_SPEED = 3;
const PIPE_GAP_START = 280;
const PIPE_GAP_MIN = 180;
const PIPE_WIDTH = 70;
const PIPE_SPAWN_INTERVAL = 1800; // ms

// Bird
const BIRD_SIZE = 50;
const BIRD_X = 120;

// ============================================================================
// AUDIO
// ============================================================================
const flapSound = Audio.load('sounds/flap.wav');
const collectSound = Audio.load('sounds/collect.wav');
const deathSound = Audio.load('sounds/death.wav');
const scoreSound = Audio.load('sounds/score.wav');

// ============================================================================
// GAME STATE
// ============================================================================
let gameState = 'start'; // 'start', 'playing', 'gameover'
let score = 0;
let highScore = 0;
let logosCollected = 0;

// Bird state
let bird = {
    x: BIRD_X,
    y: HEIGHT / 2,
    velocity: 0,
    rotation: 0,
    flapFrame: 0
};

// Pipes and collectibles
let pipes = [];
let abletonLogos = [];
let lastPipeSpawn = 0;

// Particles
let particles = [];

// Input
let mousePressed = false;

// ============================================================================
// ABLETON LOGO DRAWING
// ============================================================================
function drawAbletonLogo(x, y, size, rotation = 0) {
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(rotation);

    const barWidth = size * 0.12;
    const barHeight = size * 0.8;
    const gap = size * 0.18;
    const startX = -size * 0.4;

    // Draw 5 vertical bars (Live logo style)
    ctx.fillStyle = ABLETON_ORANGE;
    for (let i = 0; i < 5; i++) {
        const barX = startX + i * gap;
        ctx.fillRect(barX, -barHeight / 2, barWidth, barHeight);
    }

    // Glow effect
    ctx.shadowColor = ABLETON_ORANGE;
    ctx.shadowBlur = size * 0.3;
    for (let i = 0; i < 5; i++) {
        const barX = startX + i * gap;
        ctx.fillRect(barX, -barHeight / 2, barWidth, barHeight);
    }
    ctx.shadowBlur = 0;

    ctx.restore();
}

// ============================================================================
// BIRD DRAWING
// ============================================================================
function drawBird(x, y, rotation, flapFrame) {
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(rotation);

    const size = BIRD_SIZE;

    // Body (orange oval)
    ctx.fillStyle = BIRD_COLOR;
    ctx.beginPath();
    ctx.ellipse(0, 0, size * 0.5, size * 0.4, 0, 0, Math.PI * 2);
    ctx.fill();

    // Wing
    ctx.fillStyle = '#E55A2B';
    const wingY = Math.sin(flapFrame * 0.5) * 8;
    ctx.beginPath();
    ctx.ellipse(-5, wingY, size * 0.25, size * 0.15, -0.3, 0, Math.PI * 2);
    ctx.fill();

    // Eye (white)
    ctx.fillStyle = '#FFFFFF';
    ctx.beginPath();
    ctx.arc(size * 0.2, -size * 0.1, size * 0.15, 0, Math.PI * 2);
    ctx.fill();

    // Pupil
    ctx.fillStyle = '#000000';
    ctx.beginPath();
    ctx.arc(size * 0.25, -size * 0.1, size * 0.08, 0, Math.PI * 2);
    ctx.fill();

    // Beak
    ctx.fillStyle = '#FFD93D';
    ctx.beginPath();
    ctx.moveTo(size * 0.4, 0);
    ctx.lineTo(size * 0.7, size * 0.05);
    ctx.lineTo(size * 0.4, size * 0.15);
    ctx.closePath();
    ctx.fill();

    ctx.restore();
}

// ============================================================================
// PIPE DRAWING
// ============================================================================
function drawPipe(x, gapY, gapHeight) {
    const topHeight = gapY - gapHeight / 2;
    const bottomY = gapY + gapHeight / 2;
    const bottomHeight = HEIGHT - bottomY - 60; // Account for ground

    // Top pipe
    ctx.fillStyle = PIPE_COLOR;
    ctx.fillRect(x, 0, PIPE_WIDTH, topHeight);

    // Top pipe cap
    ctx.fillStyle = PIPE_HIGHLIGHT;
    ctx.fillRect(x - 5, topHeight - 30, PIPE_WIDTH + 10, 30);

    // Top pipe highlight
    ctx.fillStyle = '#444444';
    ctx.fillRect(x + 5, 0, 8, topHeight - 30);

    // Bottom pipe
    ctx.fillStyle = PIPE_COLOR;
    ctx.fillRect(x, bottomY, PIPE_WIDTH, bottomHeight);

    // Bottom pipe cap
    ctx.fillStyle = PIPE_HIGHLIGHT;
    ctx.fillRect(x - 5, bottomY, PIPE_WIDTH + 10, 30);

    // Bottom pipe highlight
    ctx.fillStyle = '#444444';
    ctx.fillRect(x + 5, bottomY + 30, 8, bottomHeight - 30);
}

// ============================================================================
// PARTICLE SYSTEM
// ============================================================================
function spawnParticles(x, y, color, count = 10) {
    for (let i = 0; i < count; i++) {
        const angle = (Math.PI * 2 * i) / count + Math.random() * 0.5;
        const speed = 2 + Math.random() * 4;
        particles.push({
            x: x,
            y: y,
            vx: Math.cos(angle) * speed,
            vy: Math.sin(angle) * speed,
            size: 4 + Math.random() * 4,
            color: color,
            life: 1.0,
            decay: 0.02 + Math.random() * 0.02
        });
    }
}

function spawnCollectParticles(x, y) {
    // Orange burst for collecting Ableton logo
    for (let i = 0; i < 15; i++) {
        const angle = (Math.PI * 2 * i) / 15;
        const speed = 3 + Math.random() * 5;
        particles.push({
            x: x,
            y: y,
            vx: Math.cos(angle) * speed,
            vy: Math.sin(angle) * speed,
            size: 6 + Math.random() * 6,
            color: ABLETON_ORANGE,
            life: 1.0,
            decay: 0.03
        });
    }
}

// ============================================================================
// GAME INITIALIZATION
// ============================================================================
function initGame() {
    score = 0;
    logosCollected = 0;

    bird = {
        x: BIRD_X,
        y: HEIGHT / 2,
        velocity: 0,
        rotation: 0,
        flapFrame: 0
    };

    pipes = [];
    abletonLogos = [];
    particles = [];
    lastPipeSpawn = 0;
}

function flap() {
    if (gameState === 'playing') {
        bird.velocity = FLAP_STRENGTH;
        bird.flapFrame = 0;
        flapSound.play(0.25);
    }
}

// ============================================================================
// SPAWN FUNCTIONS
// ============================================================================
function spawnPipe() {
    // Gap gets smaller as score increases
    const gapHeight = Math.max(PIPE_GAP_MIN, PIPE_GAP_START - score * 5);

    const minGapY = 120;
    const maxGapY = HEIGHT - 180;
    const gapY = minGapY + Math.random() * (maxGapY - minGapY);

    pipes.push({
        x: WIDTH + 50,
        gapY: gapY,
        gapHeight: gapHeight,
        passed: false
    });

    // Spawn Ableton logo in the gap (70% chance)
    if (Math.random() < 0.7) {
        abletonLogos.push({
            x: WIDTH + 50 + PIPE_WIDTH / 2,
            y: gapY,
            size: 40,
            rotation: 0,
            collected: false
        });
    }
}

// ============================================================================
// INPUT HANDLING
// ============================================================================
canvas.addEventListener('keydown', (e) => {
    if (e.key === ' ' || e.key === 'ArrowUp') {
        if (gameState === 'start') {
            gameState = 'playing';
            initGame();
            flap();
        } else if (gameState === 'playing') {
            flap();
        } else if (gameState === 'gameover') {
            gameState = 'playing';
            initGame();
        }
    }
});

canvas.addEventListener('mousedown', (e) => {
    mousePressed = true;

    if (gameState === 'start') {
        gameState = 'playing';
        initGame();
        flap();
    } else if (gameState === 'playing') {
        flap();
    } else if (gameState === 'gameover') {
        gameState = 'playing';
        initGame();
    }
});

canvas.addEventListener('mouseup', () => {
    mousePressed = false;
});

// ============================================================================
// UPDATE
// ============================================================================
let lastTime = 0;

function update(timestamp) {
    const dt = timestamp - lastTime;
    lastTime = timestamp;

    // Update particles
    for (let i = particles.length - 1; i >= 0; i--) {
        const p = particles[i];
        p.x += p.vx;
        p.y += p.vy;
        p.vy += 0.15;
        p.life -= p.decay;
        if (p.life <= 0) {
            particles.splice(i, 1);
        }
    }

    if (gameState !== 'playing') return;

    // Bird physics
    bird.velocity += GRAVITY;
    bird.y += bird.velocity;
    bird.flapFrame += 0.3;

    // Bird rotation based on velocity
    const targetRotation = Math.min(Math.max(bird.velocity * 0.05, -0.5), 1.2);
    bird.rotation += (targetRotation - bird.rotation) * 0.1;

    // Spawn pipes
    if (timestamp - lastPipeSpawn > PIPE_SPAWN_INTERVAL) {
        spawnPipe();
        lastPipeSpawn = timestamp;
    }

    // Update pipes
    for (let i = pipes.length - 1; i >= 0; i--) {
        pipes[i].x -= PIPE_SPEED;

        // Check if passed
        if (!pipes[i].passed && pipes[i].x + PIPE_WIDTH < bird.x) {
            pipes[i].passed = true;
            score++;
            scoreSound.play(0.3);
        }

        // Remove off-screen pipes
        if (pipes[i].x < -PIPE_WIDTH - 20) {
            pipes.splice(i, 1);
        }
    }

    // Update Ableton logos
    for (let i = abletonLogos.length - 1; i >= 0; i--) {
        const logo = abletonLogos[i];
        logo.x -= PIPE_SPEED;
        logo.rotation += 0.02;

        // Check collection
        if (!logo.collected) {
            const dx = bird.x - logo.x;
            const dy = bird.y - logo.y;
            const dist = Math.sqrt(dx * dx + dy * dy);

            if (dist < BIRD_SIZE / 2 + logo.size / 2) {
                logo.collected = true;
                logosCollected++;
                score += 5; // Bonus points for collecting
                collectSound.play(0.5);
                spawnCollectParticles(logo.x, logo.y);
            }
        }

        // Remove off-screen or collected logos
        if (logo.x < -50 || logo.collected) {
            abletonLogos.splice(i, 1);
        }
    }

    // Collision detection
    checkCollisions();
}

function checkCollisions() {
    // Ground collision
    if (bird.y > HEIGHT - 60 - BIRD_SIZE / 2) {
        gameOver();
        return;
    }

    // Ceiling collision
    if (bird.y < BIRD_SIZE / 2) {
        bird.y = BIRD_SIZE / 2;
        bird.velocity = 0;
    }

    // Pipe collision
    for (const pipe of pipes) {
        const birdLeft = bird.x - BIRD_SIZE / 2 + 5;
        const birdRight = bird.x + BIRD_SIZE / 2 - 5;
        const birdTop = bird.y - BIRD_SIZE / 2 + 5;
        const birdBottom = bird.y + BIRD_SIZE / 2 - 5;

        const pipeLeft = pipe.x - 5;
        const pipeRight = pipe.x + PIPE_WIDTH + 5;
        const gapTop = pipe.gapY - pipe.gapHeight / 2;
        const gapBottom = pipe.gapY + pipe.gapHeight / 2;

        // Check if bird is in pipe's x range
        if (birdRight > pipeLeft && birdLeft < pipeRight) {
            // Check if bird is outside the gap
            if (birdTop < gapTop || birdBottom > gapBottom) {
                gameOver();
                return;
            }
        }
    }
}

function gameOver() {
    gameState = 'gameover';
    if (score > highScore) {
        highScore = score;
    }
    deathSound.play(0.6);
    spawnParticles(bird.x, bird.y, BIRD_COLOR, 20);
}

// ============================================================================
// DRAW
// ============================================================================
function draw() {
    // Calculate scale to fill canvas while maintaining aspect ratio
    const canvasWidth = ctx.canvas.width;
    const canvasHeight = ctx.canvas.height;
    const scaleX = canvasWidth / DESIGN_WIDTH;
    const scaleY = canvasHeight / DESIGN_HEIGHT;
    const scale = Math.min(scaleX, scaleY);

    // Center the game if aspect ratios don't match
    const offsetX = (canvasWidth - DESIGN_WIDTH * scale) / 2;
    const offsetY = (canvasHeight - DESIGN_HEIGHT * scale) / 2;

    // Clear entire canvas first
    ctx.fillStyle = BG_COLOR;
    ctx.fillRect(0, 0, canvasWidth, canvasHeight);

    // Apply scaling transform
    ctx.save();
    ctx.translate(offsetX, offsetY);
    ctx.scale(scale, scale);

    // Background gradient
    const gradient = ctx.createLinearGradient(0, 0, 0, HEIGHT);
    gradient.addColorStop(0, '#2a2a3a');
    gradient.addColorStop(1, BG_COLOR);
    ctx.fillStyle = gradient;
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    // Draw pipes
    for (const pipe of pipes) {
        drawPipe(pipe.x, pipe.gapY, pipe.gapHeight);
    }

    // Draw Ableton logos
    for (const logo of abletonLogos) {
        if (!logo.collected) {
            drawAbletonLogo(logo.x, logo.y, logo.size, logo.rotation);
        }
    }

    // Draw ground
    ctx.fillStyle = GROUND_COLOR;
    ctx.fillRect(0, HEIGHT - 60, WIDTH, 60);

    // Ground line
    ctx.fillStyle = '#444444';
    ctx.fillRect(0, HEIGHT - 60, WIDTH, 3);

    // Ground pattern
    ctx.fillStyle = '#3a3a3a';
    for (let x = 0; x < WIDTH; x += 40) {
        ctx.fillRect(x, HEIGHT - 50, 20, 40);
    }

    // Draw particles
    for (const p of particles) {
        ctx.globalAlpha = p.life;
        ctx.fillStyle = p.color;
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.size / 2, 0, Math.PI * 2);
        ctx.fill();
    }
    ctx.globalAlpha = 1;

    // Draw bird
    if (gameState !== 'gameover') {
        drawBird(bird.x, bird.y, bird.rotation, bird.flapFrame);
    }

    // Draw UI
    drawUI();

    // Draw screens
    if (gameState === 'start') {
        drawStartScreen();
    } else if (gameState === 'gameover') {
        drawGameOverScreen();
    }

    // Restore transform
    ctx.restore();
}

function drawUI() {
    // Score
    ctx.font = 'bold 48px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = 'rgba(0, 0, 0, 0.3)';
    ctx.fillText(score.toString(), WIDTH / 2 + 3, 63);
    ctx.fillStyle = TEXT_COLOR;
    ctx.fillText(score.toString(), WIDTH / 2, 60);

    // Logos collected (smaller, corner)
    ctx.font = 'bold 20px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = ABLETON_ORANGE;
    ctx.fillText(`Logos: ${logosCollected}`, 20, 35);
}

function drawStartScreen() {
    // Semi-transparent overlay
    ctx.fillStyle = 'rgba(0, 0, 0, 0.6)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    // Title
    ctx.font = 'bold 42px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = ABLETON_ORANGE;
    ctx.fillText('FLAPPY ABLETON', WIDTH / 2, HEIGHT / 3);

    // Subtitle
    ctx.font = '20px sans-serif';
    ctx.fillStyle = TEXT_COLOR;
    ctx.fillText('Collect the Ableton logos!', WIDTH / 2, HEIGHT / 3 + 40);

    // Draw sample logo
    drawAbletonLogo(WIDTH / 2, HEIGHT / 2, 60, 0);

    // Instructions
    ctx.font = '24px sans-serif';
    ctx.fillStyle = TEXT_COLOR;
    ctx.fillText('Press SPACE or Click to flap', WIDTH / 2, HEIGHT - 120);

    ctx.font = '18px sans-serif';
    ctx.fillStyle = '#888888';
    ctx.fillText('Each logo = 5 bonus points', WIDTH / 2, HEIGHT - 80);
}

function drawGameOverScreen() {
    // Dark overlay
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    // Game Over
    ctx.font = 'bold 48px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#FF4444';
    ctx.fillText('GAME OVER', WIDTH / 2, HEIGHT / 3);

    // Score
    ctx.font = 'bold 32px sans-serif';
    ctx.fillStyle = TEXT_COLOR;
    ctx.fillText(`Score: ${score}`, WIDTH / 2, HEIGHT / 2 - 20);

    // Logos collected
    ctx.font = '24px sans-serif';
    ctx.fillStyle = ABLETON_ORANGE;
    ctx.fillText(`Logos Collected: ${logosCollected}`, WIDTH / 2, HEIGHT / 2 + 20);

    // High score
    ctx.font = '24px sans-serif';
    ctx.fillStyle = '#888888';
    ctx.fillText(`High Score: ${highScore}`, WIDTH / 2, HEIGHT / 2 + 60);

    // Restart
    ctx.font = '22px sans-serif';
    ctx.fillStyle = TEXT_COLOR;
    ctx.fillText('Press SPACE or Click to restart', WIDTH / 2, HEIGHT - 100);
}

// ============================================================================
// MAIN LOOP
// ============================================================================
function gameLoop(timestamp) {
    update(timestamp);
    draw();
    requestAnimationFrame(gameLoop);
}

// Start
console.log('Flappy Ableton loaded!');
console.log('Press SPACE or click to flap');
requestAnimationFrame(gameLoop);
