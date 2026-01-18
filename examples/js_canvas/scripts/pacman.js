// Pac-Man Clone for mgfx
// Classic arcade gameplay with progressive difficulty

// ============================================================================
// CONSTANTS & CONFIG
// ============================================================================
const CELL_SIZE = 20;
const COLS = 28;
const ROWS = 31;

// Design resolution - game is authored for this size
const DESIGN_WIDTH = 600;
const DESIGN_HEIGHT = 700;

// Use design dimensions for game logic
const WIDTH = DESIGN_WIDTH;
const HEIGHT = DESIGN_HEIGHT;

// Maze offset to center it
const MAZE_WIDTH = COLS * CELL_SIZE;
const MAZE_HEIGHT = ROWS * CELL_SIZE;
const OFFSET_X = Math.floor((WIDTH - MAZE_WIDTH) / 2);
const OFFSET_Y = 40; // Leave room for score at top

// Colors
const COLORS = {
    background: '#000000',
    wall: '#2121DE',
    dot: '#FFB8AE',
    powerPellet: '#FFB8AE',
    pacman: '#FFFF00',
    text: '#FFFFFF',
    // Ghost colors
    blinky: '#FF0000',
    pinky: '#FFB8FF',
    inky: '#00FFFF',
    clyde: '#FFB852',
    frightened: '#2121DE',
    frightenedFlash: '#FFFFFF',
    eyes: '#FFFFFF',
    pupils: '#2121DE'
};

// Game speeds (pixels per second)
const BASE_PACMAN_SPEED = 80;
const BASE_GHOST_SPEED = 75;
const FRIGHTENED_GHOST_SPEED = 40;

// Timing
const POWER_PELLET_DURATION_BASE = 8000; // ms
const SCATTER_DURATION = 7000;
const CHASE_DURATION = 20000;

// Directions
const DIR = {
    NONE: { x: 0, y: 0 },
    UP: { x: 0, y: -1 },
    DOWN: { x: 0, y: 1 },
    LEFT: { x: -1, y: 0 },
    RIGHT: { x: 1, y: 0 }
};

// ============================================================================
// SOUND EFFECTS
// ============================================================================
const sounds = {
    eat: Audio.load('sounds/hop.wav'),
    powerPellet: Audio.load('sounds/splash.wav'),
    death: Audio.load('sounds/death.wav'),
    eatGhost: Audio.load('sounds/home.wav'),
    levelComplete: Audio.load('sounds/level_complete.wav')
};

// ============================================================================
// MAZE DATA
// ============================================================================
// 0 = empty (path), 1 = wall, 2 = dot, 3 = power pellet, 4 = eaten, 5 = ghost house
const MAZE_TEMPLATE = [
    "1111111111111111111111111111",
    "1222222222222112222222222221",
    "1211112111112112111112111121",
    "1311112111112112111112111131",
    "1211112111112112111112111121",
    "1222222222222222222222222221",
    "1211112112111111112112111121",
    "1211112112111111112112111121",
    "1222222112222112222112222221",
    "1111112111110110111112111111",
    "0000012111110110111112100000",
    "0000012110000000000112100000",
    "0000012110111551110112100000",
    "1111112110100000010112111111",
    "0000002000100000010002000000",
    "1111112110100000010112111111",
    "0000012110111111110112100000",
    "0000012110000000000112100000",
    "0000012110111111110112100000",
    "1111112110111111110112111111",
    "1222222222222112222222222221",
    "1211112111112112111112111121",
    "1211112111112112111112111121",
    "1322112222222002222222112231",
    "1112112112111111112112112111",
    "1112112112111111112112112111",
    "1222222112222112222112222221",
    "1211111111112112111111111121",
    "1211111111112112111111111121",
    "1222222222222222222222222221",
    "1111111111111111111111111111"
];

let maze = [];

function initMaze() {
    maze = [];
    for (let row = 0; row < ROWS; row++) {
        maze[row] = [];
        for (let col = 0; col < COLS; col++) {
            const char = MAZE_TEMPLATE[row][col];
            maze[row][col] = parseInt(char);
        }
    }
}

function countDots() {
    let count = 0;
    for (let row = 0; row < ROWS; row++) {
        for (let col = 0; col < COLS; col++) {
            if (maze[row][col] === 2 || maze[row][col] === 3) {
                count++;
            }
        }
    }
    return count;
}

// ============================================================================
// GAME STATE
// ============================================================================
let gameState = 'start'; // 'start', 'playing', 'dying', 'levelComplete', 'gameOver'
let score = 0;
let highScore = 0;
let lives = 3;
let level = 1;
let dotsRemaining = 0;
let lastTime = 0;
let ghostsEatenThisPower = 0;

// Timers
let powerPelletTimer = 0;
let modeTimer = 0;
let currentMode = 'scatter'; // 'scatter' or 'chase'
let dyingTimer = 0;
let levelCompleteTimer = 0;

// Input
const keys = {};
let queuedDirection = DIR.NONE;

// ============================================================================
// PAC-MAN
// ============================================================================
const pacman = {
    x: 0,
    y: 0,
    gridX: 14,
    gridY: 23,
    direction: DIR.LEFT,
    nextDirection: DIR.NONE,
    mouthAngle: 0.25,
    mouthSpeed: 8,
    mouthOpen: true,
    chomping: false
};

function resetPacman() {
    pacman.gridX = 14;
    pacman.gridY = 23;
    pacman.x = pacman.gridX * CELL_SIZE;
    pacman.y = pacman.gridY * CELL_SIZE;
    pacman.direction = DIR.LEFT;
    pacman.nextDirection = DIR.NONE;
    pacman.mouthAngle = 0.25;
    pacman.chomping = false;
}

// ============================================================================
// GHOSTS
// ============================================================================
const ghostConfigs = [
    { name: 'blinky', color: COLORS.blinky, scatterX: 25, scatterY: 0, startX: 14, startY: 11, releaseDelay: 0 },
    { name: 'pinky', color: COLORS.pinky, scatterX: 2, scatterY: 0, startX: 14, startY: 14, releaseDelay: 0 },
    { name: 'inky', color: COLORS.inky, scatterX: 27, scatterY: 30, startX: 12, startY: 14, releaseDelay: 5000 },
    { name: 'clyde', color: COLORS.clyde, scatterX: 0, scatterY: 30, startX: 16, startY: 14, releaseDelay: 10000 }
];

let ghosts = [];

function createGhost(config) {
    return {
        name: config.name,
        color: config.color,
        x: config.startX * CELL_SIZE,
        y: config.startY * CELL_SIZE,
        gridX: config.startX,
        gridY: config.startY,
        direction: DIR.UP,
        scatterTarget: { x: config.scatterX, y: config.scatterY },
        mode: 'scatter', // 'scatter', 'chase', 'frightened', 'eaten'
        inHouse: config.releaseDelay > 0,
        releaseTimer: config.releaseDelay,
        startX: config.startX,
        startY: config.startY
    };
}

function resetGhosts() {
    ghosts = ghostConfigs.map(config => createGhost(config));
}

function resetGhost(ghost, config) {
    ghost.x = config.startX * CELL_SIZE;
    ghost.y = config.startY * CELL_SIZE;
    ghost.gridX = config.startX;
    ghost.gridY = config.startY;
    ghost.direction = DIR.UP;
    ghost.mode = currentMode;
    ghost.inHouse = true;
    ghost.releaseTimer = 2000; // Quick release after being eaten
}

// ============================================================================
// INPUT HANDLING
// ============================================================================
canvas.addEventListener('keydown', (e) => {
    keys[e.key] = true;

    if (e.key === ' ') {
        if (gameState === 'start' || gameState === 'gameOver') {
            startGame();
        }
    }

    // Queue direction changes
    if (gameState === 'playing') {
        if (e.key === 'ArrowUp' || e.key === 'w' || e.key === 'W') {
            queuedDirection = DIR.UP;
        } else if (e.key === 'ArrowDown' || e.key === 's' || e.key === 'S') {
            queuedDirection = DIR.DOWN;
        } else if (e.key === 'ArrowLeft' || e.key === 'a' || e.key === 'A') {
            queuedDirection = DIR.LEFT;
        } else if (e.key === 'ArrowRight' || e.key === 'd' || e.key === 'D') {
            queuedDirection = DIR.RIGHT;
        }
    }
});

canvas.addEventListener('keyup', (e) => {
    keys[e.key] = false;
});

// ============================================================================
// GAME INITIALIZATION
// ============================================================================
function startGame() {
    score = 0;
    lives = 3;
    level = 1;
    startLevel();
    gameState = 'playing';
}

function startLevel() {
    initMaze();
    dotsRemaining = countDots();
    resetPacman();
    resetGhosts();
    powerPelletTimer = 0;
    modeTimer = 0;
    currentMode = 'scatter';
    ghostsEatenThisPower = 0;
    queuedDirection = DIR.NONE;
}

function nextLevel() {
    level++;
    startLevel();
    gameState = 'playing';
}

// ============================================================================
// MOVEMENT HELPERS
// ============================================================================
function canMove(gridX, gridY) {
    // Handle tunnel wrapping
    if (gridX < 0 || gridX >= COLS) return true;
    if (gridY < 0 || gridY >= ROWS) return false;

    const cell = maze[gridY][gridX];
    return cell !== 1; // Can move if not a wall
}

function canMoveGhost(gridX, gridY, ghost) {
    if (gridX < 0 || gridX >= COLS) return true;
    if (gridY < 0 || gridY >= ROWS) return false;

    const cell = maze[gridY][gridX];

    // Ghosts can pass through ghost house door when leaving or eaten
    if (cell === 5) {
        return ghost.inHouse || ghost.mode === 'eaten';
    }

    return cell !== 1;
}

function getOppositeDirection(dir) {
    if (dir === DIR.UP) return DIR.DOWN;
    if (dir === DIR.DOWN) return DIR.UP;
    if (dir === DIR.LEFT) return DIR.RIGHT;
    if (dir === DIR.RIGHT) return DIR.LEFT;
    return DIR.NONE;
}

function wrapPosition(x, gridX) {
    if (gridX < 0) return (COLS - 1) * CELL_SIZE;
    if (gridX >= COLS) return 0;
    return x;
}

// ============================================================================
// PAC-MAN UPDATE
// ============================================================================
function updatePacman(deltaTime) {
    const speed = BASE_PACMAN_SPEED * (1 + (level - 1) * 0.05);
    const moveAmount = speed * deltaTime / 1000;

    // Check if we can turn in queued direction
    if (queuedDirection !== DIR.NONE) {
        const testX = pacman.gridX + queuedDirection.x;
        const testY = pacman.gridY + queuedDirection.y;
        if (canMove(testX, testY)) {
            pacman.direction = queuedDirection;
            queuedDirection = DIR.NONE;
        }
    }

    // Calculate target position
    const targetX = pacman.gridX * CELL_SIZE;
    const targetY = pacman.gridY * CELL_SIZE;

    // Check if at grid intersection
    const atIntersection = Math.abs(pacman.x - targetX) < 1 && Math.abs(pacman.y - targetY) < 1;

    if (atIntersection) {
        pacman.x = targetX;
        pacman.y = targetY;

        // Collect dots
        const cell = maze[pacman.gridY][pacman.gridX];
        if (cell === 2) {
            maze[pacman.gridY][pacman.gridX] = 4;
            score += 10;
            dotsRemaining--;
            sounds.eat.play(0.2);
            pacman.chomping = true;
            pacman.mouthOpen = true;
        } else if (cell === 3) {
            maze[pacman.gridY][pacman.gridX] = 4;
            score += 50;
            dotsRemaining--;
            activatePowerPellet();
            sounds.powerPellet.play(0.5);
            pacman.chomping = true;
            pacman.mouthOpen = true;
        }

        // Try to continue in current direction
        const nextX = pacman.gridX + pacman.direction.x;
        const nextY = pacman.gridY + pacman.direction.y;

        if (canMove(nextX, nextY)) {
            pacman.gridX = nextX;
            pacman.gridY = nextY;

            // Handle tunnel
            if (pacman.gridX < 0) {
                pacman.gridX = COLS - 1;
                pacman.x = pacman.gridX * CELL_SIZE;
            }
            if (pacman.gridX >= COLS) {
                pacman.gridX = 0;
                pacman.x = 0;
            }
        }
    } else {
        // Move towards grid position
        const dx = targetX - pacman.x;
        const dy = targetY - pacman.y;

        if (Math.abs(dx) > 0) {
            pacman.x += Math.sign(dx) * Math.min(moveAmount, Math.abs(dx));
        }
        if (Math.abs(dy) > 0) {
            pacman.y += Math.sign(dy) * Math.min(moveAmount, Math.abs(dy));
        }
    }

    // Handle tunnel wrapping
    if (pacman.x < -CELL_SIZE) pacman.x = COLS * CELL_SIZE;
    if (pacman.x > COLS * CELL_SIZE) pacman.x = -CELL_SIZE;

    // Animate mouth - only when chomping (eating dots)
    if (pacman.chomping) {
        if (pacman.mouthOpen) {
            pacman.mouthAngle += pacman.mouthSpeed * deltaTime / 1000;
            if (pacman.mouthAngle >= 0.4) {
                pacman.mouthAngle = 0.4;
                pacman.mouthOpen = false;
            }
        } else {
            pacman.mouthAngle -= pacman.mouthSpeed * deltaTime / 1000;
            if (pacman.mouthAngle <= 0.15) {
                pacman.mouthAngle = 0.15;
                pacman.chomping = false;  // Stop after one chomp
            }
        }
    }
}

// ============================================================================
// GHOST AI
// ============================================================================
function getGhostTarget(ghost) {
    if (ghost.mode === 'scatter') {
        return ghost.scatterTarget;
    }

    if (ghost.mode === 'frightened') {
        // Random movement
        return { x: Math.floor(Math.random() * COLS), y: Math.floor(Math.random() * ROWS) };
    }

    if (ghost.mode === 'eaten') {
        // Return to ghost house
        return { x: 14, y: 14 };
    }

    // Chase mode - different targeting for each ghost
    switch (ghost.name) {
        case 'blinky':
            // Direct chase
            return { x: pacman.gridX, y: pacman.gridY };

        case 'pinky':
            // Target 4 tiles ahead
            return {
                x: pacman.gridX + pacman.direction.x * 4,
                y: pacman.gridY + pacman.direction.y * 4
            };

        case 'inky':
            // Complex targeting - simplified to semi-random chase
            const blinky = ghosts[0];
            return {
                x: pacman.gridX + (pacman.gridX - blinky.gridX),
                y: pacman.gridY + (pacman.gridY - blinky.gridY)
            };

        case 'clyde':
            // Chase when far, scatter when close
            const dist = Math.abs(pacman.gridX - ghost.gridX) + Math.abs(pacman.gridY - ghost.gridY);
            if (dist > 8) {
                return { x: pacman.gridX, y: pacman.gridY };
            } else {
                return ghost.scatterTarget;
            }

        default:
            return { x: pacman.gridX, y: pacman.gridY };
    }
}

function updateGhost(ghost, deltaTime, index) {
    // Handle release from ghost house
    if (ghost.inHouse) {
        ghost.releaseTimer -= deltaTime;
        if (ghost.releaseTimer <= 0) {
            ghost.inHouse = false;
            ghost.gridX = 14;
            ghost.gridY = 11;
            ghost.x = ghost.gridX * CELL_SIZE;
            ghost.y = ghost.gridY * CELL_SIZE;
            ghost.direction = DIR.LEFT;
        }
        return;
    }

    // Check if returned to ghost house when eaten
    if (ghost.mode === 'eaten') {
        if (ghost.gridX === 14 && ghost.gridY === 14) {
            ghost.mode = currentMode;
            ghost.inHouse = true;
            ghost.releaseTimer = 1000;
            return;
        }
    }

    // Calculate speed
    let speed = BASE_GHOST_SPEED * (1 + (level - 1) * 0.1);
    if (ghost.mode === 'frightened') {
        speed = FRIGHTENED_GHOST_SPEED;
    } else if (ghost.mode === 'eaten') {
        speed = BASE_GHOST_SPEED * 2; // Fast return
    }

    const moveAmount = speed * deltaTime / 1000;

    // Target position
    const targetX = ghost.gridX * CELL_SIZE;
    const targetY = ghost.gridY * CELL_SIZE;

    // Check if at intersection
    const atIntersection = Math.abs(ghost.x - targetX) < 1 && Math.abs(ghost.y - targetY) < 1;

    if (atIntersection) {
        ghost.x = targetX;
        ghost.y = targetY;

        // Choose next direction
        const target = getGhostTarget(ghost);
        const possibleDirs = [DIR.UP, DIR.DOWN, DIR.LEFT, DIR.RIGHT];
        const opposite = getOppositeDirection(ghost.direction);

        let bestDir = ghost.direction;
        let bestDist = Infinity;

        for (const dir of possibleDirs) {
            // Can't reverse (except when frightened mode starts)
            if (dir === opposite) continue;

            const nextX = ghost.gridX + dir.x;
            const nextY = ghost.gridY + dir.y;

            if (!canMoveGhost(nextX, nextY, ghost)) continue;

            const dist = Math.pow(nextX - target.x, 2) + Math.pow(nextY - target.y, 2);

            if (dist < bestDist) {
                bestDist = dist;
                bestDir = dir;
            }
        }

        ghost.direction = bestDir;

        // Move to next cell
        ghost.gridX += ghost.direction.x;
        ghost.gridY += ghost.direction.y;

        // Handle tunnel
        if (ghost.gridX < 0) ghost.gridX = COLS - 1;
        if (ghost.gridX >= COLS) ghost.gridX = 0;
    } else {
        // Move towards grid position
        const dx = targetX - ghost.x;
        const dy = targetY - ghost.y;

        if (Math.abs(dx) > 0) {
            ghost.x += Math.sign(dx) * Math.min(moveAmount, Math.abs(dx));
        }
        if (Math.abs(dy) > 0) {
            ghost.y += Math.sign(dy) * Math.min(moveAmount, Math.abs(dy));
        }
    }

    // Handle tunnel wrapping
    if (ghost.x < -CELL_SIZE) ghost.x = COLS * CELL_SIZE;
    if (ghost.x > COLS * CELL_SIZE) ghost.x = -CELL_SIZE;
}

function activatePowerPellet() {
    const duration = Math.max(2000, POWER_PELLET_DURATION_BASE - (level - 1) * 500);
    powerPelletTimer = duration;
    ghostsEatenThisPower = 0;

    for (const ghost of ghosts) {
        if (ghost.mode !== 'eaten' && !ghost.inHouse) {
            ghost.mode = 'frightened';
            // Reverse direction
            ghost.direction = getOppositeDirection(ghost.direction);
        }
    }
}

// ============================================================================
// COLLISION DETECTION
// ============================================================================
function checkCollisions() {
    const pacmanCenterX = pacman.x + CELL_SIZE / 2;
    const pacmanCenterY = pacman.y + CELL_SIZE / 2;

    for (let i = 0; i < ghosts.length; i++) {
        const ghost = ghosts[i];
        if (ghost.inHouse) continue;

        const ghostCenterX = ghost.x + CELL_SIZE / 2;
        const ghostCenterY = ghost.y + CELL_SIZE / 2;

        const dist = Math.sqrt(
            Math.pow(pacmanCenterX - ghostCenterX, 2) +
            Math.pow(pacmanCenterY - ghostCenterY, 2)
        );

        if (dist < CELL_SIZE * 0.8) {
            if (ghost.mode === 'frightened') {
                // Eat ghost
                ghost.mode = 'eaten';
                ghostsEatenThisPower++;
                const points = 200 * Math.pow(2, ghostsEatenThisPower - 1);
                score += points;
                sounds.eatGhost.play(0.6);
            } else if (ghost.mode !== 'eaten') {
                // Pac-Man dies
                pacmanDeath();
                return;
            }
        }
    }
}

function pacmanDeath() {
    gameState = 'dying';
    dyingTimer = 1500;
    sounds.death.play(0.8);
}

// ============================================================================
// UPDATE
// ============================================================================
function update(timestamp) {
    const deltaTime = Math.min(timestamp - lastTime, 50);
    lastTime = timestamp;

    if (gameState !== 'playing') {
        if (gameState === 'dying') {
            dyingTimer -= deltaTime;
            if (dyingTimer <= 0) {
                lives--;
                if (lives <= 0) {
                    gameState = 'gameOver';
                    if (score > highScore) highScore = score;
                } else {
                    resetPacman();
                    resetGhosts();
                    powerPelletTimer = 0;
                    gameState = 'playing';
                }
            }
        } else if (gameState === 'levelComplete') {
            levelCompleteTimer -= deltaTime;
            if (levelCompleteTimer <= 0) {
                nextLevel();
            }
        }
        return;
    }

    // Update mode timer
    modeTimer += deltaTime;
    if (currentMode === 'scatter' && modeTimer >= SCATTER_DURATION) {
        currentMode = 'chase';
        modeTimer = 0;
        for (const ghost of ghosts) {
            if (ghost.mode === 'scatter') {
                ghost.mode = 'chase';
            }
        }
    } else if (currentMode === 'chase' && modeTimer >= CHASE_DURATION) {
        currentMode = 'scatter';
        modeTimer = 0;
        for (const ghost of ghosts) {
            if (ghost.mode === 'chase') {
                ghost.mode = 'scatter';
            }
        }
    }

    // Update power pellet timer
    if (powerPelletTimer > 0) {
        powerPelletTimer -= deltaTime;
        if (powerPelletTimer <= 0) {
            for (const ghost of ghosts) {
                if (ghost.mode === 'frightened') {
                    ghost.mode = currentMode;
                }
            }
        }
    }

    // Update Pac-Man
    updatePacman(deltaTime);

    // Update ghosts
    for (let i = 0; i < ghosts.length; i++) {
        updateGhost(ghosts[i], deltaTime, i);
    }

    // Check collisions
    checkCollisions();

    // Check level complete
    if (dotsRemaining <= 0) {
        gameState = 'levelComplete';
        levelCompleteTimer = 2000;
        sounds.levelComplete.play(0.7);
    }
}

// ============================================================================
// DRAWING
// ============================================================================
function drawMaze() {
    for (let row = 0; row < ROWS; row++) {
        for (let col = 0; col < COLS; col++) {
            const cell = maze[row][col];
            const x = OFFSET_X + col * CELL_SIZE;
            const y = OFFSET_Y + row * CELL_SIZE;

            if (cell === 1) {
                // Wall
                ctx.fillStyle = COLORS.wall;
                ctx.fillRect(x + 2, y + 2, CELL_SIZE - 4, CELL_SIZE - 4);
            } else if (cell === 2) {
                // Dot
                ctx.fillStyle = COLORS.dot;
                ctx.beginPath();
                ctx.arc(x + CELL_SIZE / 2, y + CELL_SIZE / 2, 2, 0, Math.PI * 2);
                ctx.fill();
            } else if (cell === 3) {
                // Power pellet (pulsing)
                const pulse = 0.5 + 0.5 * Math.sin(Date.now() / 200);
                ctx.fillStyle = COLORS.powerPellet;
                ctx.beginPath();
                ctx.arc(x + CELL_SIZE / 2, y + CELL_SIZE / 2, 4 + pulse * 2, 0, Math.PI * 2);
                ctx.fill();
            }
        }
    }
}

function drawPacman() {
    const x = OFFSET_X + pacman.x + CELL_SIZE / 2;
    const y = OFFSET_Y + pacman.y + CELL_SIZE / 2;

    // Calculate rotation based on direction
    let rotation = 0;
    if (pacman.direction === DIR.RIGHT) rotation = 0;
    else if (pacman.direction === DIR.DOWN) rotation = Math.PI / 2;
    else if (pacman.direction === DIR.LEFT) rotation = Math.PI;
    else if (pacman.direction === DIR.UP) rotation = -Math.PI / 2;

    ctx.fillStyle = COLORS.pacman;
    ctx.beginPath();
    ctx.arc(x, y, CELL_SIZE / 2 - 2,
            rotation + pacman.mouthAngle * Math.PI,
            rotation - pacman.mouthAngle * Math.PI + 2 * Math.PI);
    ctx.lineTo(x, y);
    ctx.fill();
}

function drawPacmanDying() {
    const x = OFFSET_X + pacman.x + CELL_SIZE / 2;
    const y = OFFSET_Y + pacman.y + CELL_SIZE / 2;

    // Death animation - Pac-Man shrinks
    const progress = 1 - (dyingTimer / 1500);
    const startAngle = -Math.PI / 2 + progress * Math.PI;
    const endAngle = -Math.PI / 2 - progress * Math.PI + 2 * Math.PI;

    ctx.fillStyle = COLORS.pacman;
    ctx.beginPath();
    ctx.arc(x, y, CELL_SIZE / 2 - 2, startAngle, endAngle);
    ctx.lineTo(x, y);
    ctx.fill();
}

function drawGhost(ghost) {
    const x = OFFSET_X + ghost.x;
    const y = OFFSET_Y + ghost.y;
    const size = CELL_SIZE;

    // Determine color
    let bodyColor = ghost.color;
    if (ghost.mode === 'frightened') {
        // Flash when power pellet is about to end
        if (powerPelletTimer < 2000 && Math.floor(powerPelletTimer / 200) % 2 === 0) {
            bodyColor = COLORS.frightenedFlash;
        } else {
            bodyColor = COLORS.frightened;
        }
    } else if (ghost.mode === 'eaten') {
        // Only draw eyes
        drawGhostEyes(x, y, ghost.direction);
        return;
    }

    // Draw body
    ctx.fillStyle = bodyColor;

    // Top half (rounded)
    ctx.beginPath();
    ctx.arc(x + size / 2, y + size / 2, size / 2 - 2, Math.PI, 0);
    ctx.lineTo(x + size - 2, y + size - 2);

    // Wavy bottom
    const wave = 3;
    for (let i = 0; i < 3; i++) {
        const wx = x + 2 + i * (size - 4) / 3;
        ctx.lineTo(wx + (size - 4) / 6, y + size - 2 - wave);
        ctx.lineTo(wx + (size - 4) / 3, y + size - 2);
    }

    ctx.lineTo(x + 2, y + size - 2);
    ctx.closePath();
    ctx.fill();

    // Draw eyes
    drawGhostEyes(x, y, ghost.direction, ghost.mode === 'frightened');
}

function drawGhostEyes(x, y, direction, frightened = false) {
    const size = CELL_SIZE;

    if (frightened) {
        // Frightened eyes (simple)
        ctx.fillStyle = COLORS.text;
        ctx.fillRect(x + size / 4 - 2, y + size / 3, 4, 4);
        ctx.fillRect(x + 3 * size / 4 - 2, y + size / 3, 4, 4);
        return;
    }

    // Eye whites
    ctx.fillStyle = COLORS.eyes;
    ctx.beginPath();
    ctx.ellipse(x + size / 3, y + size / 3 + 2, 4, 5, 0, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.ellipse(x + 2 * size / 3, y + size / 3 + 2, 4, 5, 0, 0, Math.PI * 2);
    ctx.fill();

    // Pupils (look in direction of movement)
    let pupilOffsetX = 0, pupilOffsetY = 0;
    if (direction === DIR.LEFT) pupilOffsetX = -2;
    else if (direction === DIR.RIGHT) pupilOffsetX = 2;
    else if (direction === DIR.UP) pupilOffsetY = -2;
    else if (direction === DIR.DOWN) pupilOffsetY = 2;

    ctx.fillStyle = COLORS.pupils;
    ctx.beginPath();
    ctx.arc(x + size / 3 + pupilOffsetX, y + size / 3 + 2 + pupilOffsetY, 2, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.arc(x + 2 * size / 3 + pupilOffsetX, y + size / 3 + 2 + pupilOffsetY, 2, 0, Math.PI * 2);
    ctx.fill();
}

function drawUI() {
    // Score
    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 16px monospace';
    ctx.textAlign = 'left';
    ctx.fillText(`SCORE: ${score}`, 10, 25);

    // High score
    ctx.textAlign = 'center';
    ctx.fillText(`HIGH SCORE: ${highScore}`, WIDTH / 2, 25);

    // Level
    ctx.textAlign = 'right';
    ctx.fillText(`LEVEL: ${level}`, WIDTH - 100, 25);

    // Lives
    ctx.fillText(`LIVES:`, WIDTH - 10, 25);
    for (let i = 0; i < lives - 1; i++) {
        // Draw small Pac-Man for each life
        const lifeX = WIDTH - 80 - i * 25;
        ctx.fillStyle = COLORS.pacman;
        ctx.beginPath();
        ctx.arc(lifeX, 20, 8, 0.25 * Math.PI, 1.75 * Math.PI);
        ctx.lineTo(lifeX, 20);
        ctx.fill();
    }
}

function drawStartScreen() {
    ctx.fillStyle = COLORS.background;
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    // Title
    ctx.fillStyle = COLORS.pacman;
    ctx.font = 'bold 48px monospace';
    ctx.textAlign = 'center';
    ctx.fillText('PAC-MAN', WIDTH / 2, 120);

    // Draw Pac-Man
    ctx.beginPath();
    ctx.arc(WIDTH / 2, 200, 40, 0.25 * Math.PI, 1.75 * Math.PI);
    ctx.lineTo(WIDTH / 2, 200);
    ctx.fill();

    // Draw ghosts
    const ghostColors = [COLORS.blinky, COLORS.pinky, COLORS.inky, COLORS.clyde];
    for (let i = 0; i < 4; i++) {
        const gx = WIDTH / 2 - 90 + i * 60;
        ctx.fillStyle = ghostColors[i];
        ctx.beginPath();
        ctx.arc(gx, 300, 20, Math.PI, 0);
        ctx.lineTo(gx + 20, 320);
        ctx.lineTo(gx + 10, 315);
        ctx.lineTo(gx, 320);
        ctx.lineTo(gx - 10, 315);
        ctx.lineTo(gx - 20, 320);
        ctx.closePath();
        ctx.fill();
    }

    // Instructions
    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 20px monospace';
    ctx.fillText('PRESS SPACE TO START', WIDTH / 2, 400);

    ctx.font = '16px monospace';
    ctx.fillText('ARROWS or WASD to move', WIDTH / 2, 450);
    ctx.fillText('Eat all dots to advance', WIDTH / 2, 480);
    ctx.fillText('Power pellets let you eat ghosts!', WIDTH / 2, 510);

    if (highScore > 0) {
        ctx.fillStyle = COLORS.pacman;
        ctx.fillText(`HIGH SCORE: ${highScore}`, WIDTH / 2, 560);
    }
}

function drawGameOver() {
    ctx.fillStyle = 'rgba(0, 0, 0, 0.8)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    ctx.fillStyle = '#FF0000';
    ctx.font = 'bold 48px monospace';
    ctx.textAlign = 'center';
    ctx.fillText('GAME OVER', WIDTH / 2, HEIGHT / 2 - 40);

    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 24px monospace';
    ctx.fillText(`FINAL SCORE: ${score}`, WIDTH / 2, HEIGHT / 2 + 20);

    if (score >= highScore && score > 0) {
        ctx.fillStyle = COLORS.pacman;
        ctx.fillText('NEW HIGH SCORE!', WIDTH / 2, HEIGHT / 2 + 60);
    }

    ctx.fillStyle = COLORS.text;
    ctx.font = '20px monospace';
    ctx.fillText('PRESS SPACE TO PLAY AGAIN', WIDTH / 2, HEIGHT / 2 + 120);
}

function drawLevelComplete() {
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    ctx.fillStyle = COLORS.pacman;
    ctx.font = 'bold 40px monospace';
    ctx.textAlign = 'center';
    ctx.fillText(`LEVEL ${level} COMPLETE!`, WIDTH / 2, HEIGHT / 2 - 20);

    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 24px monospace';
    ctx.fillText(`SCORE: ${score}`, WIDTH / 2, HEIGHT / 2 + 30);
}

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
    ctx.fillStyle = COLORS.background;
    ctx.fillRect(0, 0, canvasWidth, canvasHeight);

    // Apply scaling transform
    ctx.save();
    ctx.translate(offsetX, offsetY);
    ctx.scale(scale, scale);

    if (gameState === 'start') {
        drawStartScreen();
        ctx.restore();
        return;
    }

    // Draw game elements
    drawMaze();

    // Draw ghosts
    for (const ghost of ghosts) {
        if (!ghost.inHouse || ghost.mode === 'eaten') {
            drawGhost(ghost);
        }
    }

    // Draw Pac-Man
    if (gameState === 'dying') {
        drawPacmanDying();
    } else if (gameState !== 'gameOver') {
        drawPacman();
    }

    drawUI();

    // Overlays
    if (gameState === 'gameOver') {
        drawGameOver();
    } else if (gameState === 'levelComplete') {
        drawLevelComplete();
    }

    // Restore transform
    ctx.restore();
}

// ============================================================================
// GAME LOOP
// ============================================================================
function gameLoop(timestamp) {
    update(timestamp);
    draw();
    requestAnimationFrame(gameLoop);
}

// Start
console.log('Pac-Man loaded!');
console.log('Press SPACE to start');
requestAnimationFrame(gameLoop);
