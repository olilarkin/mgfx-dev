// Frogger - Classic arcade game clone
// Controls: Arrow keys or WASD to move

// Design resolution - game is authored for this size
const DESIGN_WIDTH = 800;
const DESIGN_HEIGHT = 600;

// Use design dimensions for game logic
const WIDTH = DESIGN_WIDTH;
const HEIGHT = DESIGN_HEIGHT;

// Grid configuration
const GRID_SIZE = 40;
const COLS = Math.floor(WIDTH / GRID_SIZE);
const ROWS = 13;
const GAME_HEIGHT = ROWS * GRID_SIZE;
const UI_HEIGHT = HEIGHT - GAME_HEIGHT;

// Colors
const COLORS = {
    water: '#1a3a5c',
    road: '#333333',
    grass: '#2d5a27',
    median: '#2d5a27',
    frog: '#32cd32',
    frogDark: '#228b22',
    frogEye: '#ffffff',
    log: '#8b4513',
    logDark: '#5d2e0a',
    turtle: '#2e8b57',
    turtleDark: '#1e5a3a',
    turtleShell: '#3cb371',
    car1: '#ff4444',
    car2: '#ffff44',
    car3: '#ff44ff',
    truck: '#ffffff',
    homeSlot: '#1a3a5c',
    homeFilled: '#32cd32',
    text: '#ffffff',
    death: '#ff0000'
};

// Sound effects
const hopSound = Audio.load('sounds/hop.wav');
const deathSound = Audio.load('sounds/death.wav');
const splashSound = Audio.load('sounds/splash.wav');
const homeSound = Audio.load('sounds/home.wav');
const levelCompleteSound = Audio.load('sounds/level_complete.wav');

// Game states
const STATE = {
    START: 'start',
    PLAYING: 'playing',
    DYING: 'dying',
    LEVEL_COMPLETE: 'level_complete',
    GAME_OVER: 'game_over'
};

// Lane types
const LANE = {
    HOME: 'home',
    RIVER: 'river',
    SAFE: 'safe',
    ROAD: 'road'
};

// Game state
let gameState = STATE.START;
let score = 0;
let highScore = 0;
let lives = 3;
let level = 1;
let lastTime = 0;
let deathTimer = 0;
let levelCompleteTimer = 0;

// Frog state
let frog = {
    x: 0,
    y: 0,
    gridX: 0,
    gridY: 0,
    direction: 'up',
    riding: null,
    hopProgress: 0,
    isHopping: false,
    startX: 0,
    startY: 0,
    targetX: 0,
    targetY: 0
};

// Home slots (5 slots at top)
let homeSlots = [];

// Lane configuration
let lanes = [];

// Moving objects
let vehicles = [];
let riverObjects = [];

// Input state
const keys = {};
let lastKeyTime = 0;
let currentTime = 0;
const KEY_COOLDOWN = 150;

// Initialize home slots
function initHomeSlots() {
    homeSlots = [];
    const slotWidth = GRID_SIZE;
    const spacing = (WIDTH - 5 * slotWidth) / 6;
    for (let i = 0; i < 5; i++) {
        homeSlots.push({
            x: spacing + i * (slotWidth + spacing),
            y: GRID_SIZE * 0.5,
            width: slotWidth,
            height: GRID_SIZE * 0.8,
            filled: false
        });
    }
}

// Initialize lanes
function initLanes() {
    lanes = [
        { type: LANE.HOME, y: 0 },
        { type: LANE.RIVER, y: 1, speed: 0.8, direction: -1, objectType: 'log', objectLength: 3, spacing: 200 },
        { type: LANE.RIVER, y: 2, speed: 1.2, direction: 1, objectType: 'turtle', objectLength: 3, spacing: 150 },
        { type: LANE.RIVER, y: 3, speed: 0.6, direction: -1, objectType: 'log', objectLength: 4, spacing: 250 },
        { type: LANE.RIVER, y: 4, speed: 1.0, direction: 1, objectType: 'turtle', objectLength: 2, spacing: 180 },
        { type: LANE.RIVER, y: 5, speed: 0.9, direction: -1, objectType: 'log', objectLength: 3, spacing: 220 },
        { type: LANE.SAFE, y: 6 },
        { type: LANE.ROAD, y: 7, speed: 1.5, direction: 1, objectType: 'car1', objectLength: 1, spacing: 200 },
        { type: LANE.ROAD, y: 8, speed: 2.0, direction: -1, objectType: 'car2', objectLength: 1, spacing: 250 },
        { type: LANE.ROAD, y: 9, speed: 1.0, direction: 1, objectType: 'truck', objectLength: 2, spacing: 300 },
        { type: LANE.ROAD, y: 10, speed: 1.8, direction: -1, objectType: 'car3', objectLength: 1, spacing: 180 },
        { type: LANE.ROAD, y: 11, speed: 1.2, direction: 1, objectType: 'car1', objectLength: 1, spacing: 220 },
        { type: LANE.SAFE, y: 12 }
    ];
}

// Spawn objects for a lane
function spawnLaneObjects(lane) {
    const speedMultiplier = 1 + (level - 1) * 0.1;
    const baseSpeed = lane.speed * speedMultiplier * 60;

    let x = Math.random() * 100;
    while (x < WIDTH + 200) {
        const obj = {
            x: x,
            y: lane.y * GRID_SIZE,
            width: lane.objectLength * GRID_SIZE,
            height: GRID_SIZE * 0.8,
            speed: baseSpeed * lane.direction,
            type: lane.objectType,
            laneY: lane.y
        };

        if (lane.type === LANE.RIVER) {
            riverObjects.push(obj);
        } else if (lane.type === LANE.ROAD) {
            vehicles.push(obj);
        }

        x += lane.spacing + Math.random() * 100;
    }
}

// Initialize all objects
function initObjects() {
    vehicles = [];
    riverObjects = [];

    for (const lane of lanes) {
        if (lane.type === LANE.RIVER || lane.type === LANE.ROAD) {
            spawnLaneObjects(lane);
        }
    }
}

// Reset frog to start position
function resetFrog() {
    frog.gridX = Math.floor(COLS / 2);
    frog.gridY = ROWS - 1;
    frog.x = frog.gridX * GRID_SIZE;
    frog.y = frog.gridY * GRID_SIZE;
    frog.direction = 'up';
    frog.riding = null;
    frog.isHopping = false;
    frog.hopProgress = 0;
}

// Start new game
function startGame() {
    score = 0;
    lives = 3;
    level = 1;
    initHomeSlots();
    initLanes();
    initObjects();
    resetFrog();
    gameState = STATE.PLAYING;
}

// Start new level
function startLevel() {
    level++;
    initHomeSlots();
    initObjects();
    resetFrog();
    gameState = STATE.PLAYING;
}

// Handle frog death
function frogDeath(cause) {
    lives--;
    gameState = STATE.DYING;
    deathTimer = 1000;

    // Play appropriate sound
    if (cause === 'water') {
        splashSound.play();
    } else {
        deathSound.play();
    }
}

// Move frog
function moveFrog(dx, dy) {
    if (frog.isHopping) return;

    if (currentTime - lastKeyTime < KEY_COOLDOWN) return;
    lastKeyTime = currentTime;

    const newGridX = frog.gridX + dx;
    const newGridY = frog.gridY + dy;

    // Boundary check
    if (newGridX < 0 || newGridX >= COLS) return;
    if (newGridY < 0 || newGridY >= ROWS) return;

    // Set direction
    if (dx > 0) frog.direction = 'right';
    else if (dx < 0) frog.direction = 'left';
    else if (dy < 0) frog.direction = 'up';
    else if (dy > 0) frog.direction = 'down';

    // Start hop animation
    frog.isHopping = true;
    frog.hopProgress = 0;
    frog.startX = frog.x;
    frog.startY = frog.y;
    frog.targetX = newGridX * GRID_SIZE;
    frog.targetY = newGridY * GRID_SIZE;
    frog.gridX = newGridX;
    frog.gridY = newGridY;

    // Play hop sound
    hopSound.play();

    // Score for moving forward
    if (dy < 0) {
        score += 10;
    }

    // Clear riding state when moving
    frog.riding = null;
}

// Update hop animation
function updateHop(deltaTime) {
    if (!frog.isHopping) return;

    frog.hopProgress += deltaTime / 100;

    if (frog.hopProgress >= 1) {
        frog.hopProgress = 1;
        frog.isHopping = false;
        frog.x = frog.targetX;
        frog.y = frog.targetY;
    } else {
        // Smooth hop with slight arc
        const t = frog.hopProgress;
        const easeT = t < 0.5 ? 2 * t * t : 1 - Math.pow(-2 * t + 2, 2) / 2;
        frog.x = frog.startX + (frog.targetX - frog.startX) * easeT;
        frog.y = frog.startY + (frog.targetY - frog.startY) * easeT;
    }
}

// Update moving objects
function updateObjects(deltaTime) {
    const dt = deltaTime / 1000;

    // Update vehicles
    for (const v of vehicles) {
        v.x += v.speed * dt;

        // Wrap around
        if (v.speed > 0 && v.x > WIDTH) {
            v.x = -v.width;
        } else if (v.speed < 0 && v.x + v.width < 0) {
            v.x = WIDTH;
        }
    }

    // Update river objects
    for (const r of riverObjects) {
        r.x += r.speed * dt;

        // Wrap around
        if (r.speed > 0 && r.x > WIDTH) {
            r.x = -r.width;
        } else if (r.speed < 0 && r.x + r.width < 0) {
            r.x = WIDTH;
        }
    }
}

// Check collisions
function checkCollisions() {
    if (frog.isHopping) return;

    const frogRect = {
        x: frog.x + 4,
        y: frog.y + 4,
        width: GRID_SIZE - 8,
        height: GRID_SIZE - 8
    };

    const lane = lanes[frog.gridY];

    // Check home slots
    if (lane && lane.type === LANE.HOME) {
        for (const slot of homeSlots) {
            if (!slot.filled &&
                frog.x + GRID_SIZE / 2 > slot.x &&
                frog.x + GRID_SIZE / 2 < slot.x + slot.width) {
                slot.filled = true;
                score += 50;
                homeSound.play();

                // Check if all slots filled
                if (homeSlots.every(s => s.filled)) {
                    score += 1000;
                    gameState = STATE.LEVEL_COMPLETE;
                    levelCompleteTimer = 2000;
                    levelCompleteSound.play();
                    return;
                }

                resetFrog();
                return;
            }
        }
        // Missed a slot - death (into water)
        frogDeath('water');
        return;
    }

    // Check road collisions
    if (lane && lane.type === LANE.ROAD) {
        for (const v of vehicles) {
            if (v.laneY === frog.gridY && rectsOverlap(frogRect, v)) {
                frogDeath('car');
                return;
            }
        }
    }

    // Check river
    if (lane && lane.type === LANE.RIVER) {
        let onPlatform = false;

        for (const r of riverObjects) {
            if (r.laneY === frog.gridY && rectsOverlap(frogRect, r)) {
                onPlatform = true;
                frog.riding = r;
                break;
            }
        }

        if (!onPlatform) {
            frogDeath('water');
            return;
        }
    }
}

// Rectangle overlap test
function rectsOverlap(a, b) {
    return a.x < b.x + b.width &&
           a.x + a.width > b.x &&
           a.y < b.y + b.height &&
           a.y + a.height > b.y;
}

// Update frog riding on platform
function updateRiding(deltaTime) {
    if (frog.riding && !frog.isHopping) {
        const dt = deltaTime / 1000;
        frog.x += frog.riding.speed * dt;

        // Check if frog went off screen (fell into water)
        if (frog.x < -GRID_SIZE || frog.x > WIDTH) {
            frogDeath('water');
        }
    }
}

// Main update function
function update(deltaTime) {
    if (gameState === STATE.PLAYING) {
        // Handle input
        if (keys['ArrowUp'] || keys['w'] || keys['W']) moveFrog(0, -1);
        else if (keys['ArrowDown'] || keys['s'] || keys['S']) moveFrog(0, 1);
        else if (keys['ArrowLeft'] || keys['a'] || keys['A']) moveFrog(-1, 0);
        else if (keys['ArrowRight'] || keys['d'] || keys['D']) moveFrog(1, 0);

        updateHop(deltaTime);
        updateObjects(deltaTime);
        updateRiding(deltaTime);
        checkCollisions();
    } else if (gameState === STATE.DYING) {
        deathTimer -= deltaTime;
        if (deathTimer <= 0) {
            if (lives <= 0) {
                gameState = STATE.GAME_OVER;
                if (score > highScore) highScore = score;
            } else {
                resetFrog();
                gameState = STATE.PLAYING;
            }
        }
    } else if (gameState === STATE.LEVEL_COMPLETE) {
        levelCompleteTimer -= deltaTime;
        if (levelCompleteTimer <= 0) {
            startLevel();
        }
    }
}

// Draw pixel-art frog
function drawFrog(x, y, dir) {
    const s = GRID_SIZE / 10;
    ctx.fillStyle = COLORS.frog;

    ctx.save();
    ctx.translate(x + GRID_SIZE / 2, y + GRID_SIZE / 2);

    // Rotate based on direction
    if (dir === 'right') ctx.rotate(Math.PI / 2);
    else if (dir === 'down') ctx.rotate(Math.PI);
    else if (dir === 'left') ctx.rotate(-Math.PI / 2);

    ctx.translate(-GRID_SIZE / 2, -GRID_SIZE / 2);

    // Body
    ctx.fillStyle = COLORS.frog;
    ctx.fillRect(3*s, 3*s, 4*s, 5*s);

    // Head
    ctx.fillRect(2*s, 1*s, 6*s, 3*s);

    // Back legs
    ctx.fillRect(1*s, 6*s, 2*s, 3*s);
    ctx.fillRect(7*s, 6*s, 2*s, 3*s);

    // Front legs
    ctx.fillRect(1*s, 2*s, 2*s, 2*s);
    ctx.fillRect(7*s, 2*s, 2*s, 2*s);

    // Eyes
    ctx.fillStyle = COLORS.frogEye;
    ctx.fillRect(2*s, 1*s, 2*s, 2*s);
    ctx.fillRect(6*s, 1*s, 2*s, 2*s);

    // Pupils
    ctx.fillStyle = '#000000';
    ctx.fillRect(2.5*s, 1.5*s, s, s);
    ctx.fillRect(6.5*s, 1.5*s, s, s);

    ctx.restore();
}

// Draw death animation
function drawDeathFrog(x, y) {
    const progress = 1 - (deathTimer / 1000);
    const s = GRID_SIZE / 10;

    ctx.save();
    ctx.translate(x + GRID_SIZE / 2, y + GRID_SIZE / 2);
    ctx.rotate(progress * Math.PI * 2);
    ctx.globalAlpha = 1 - progress;
    ctx.translate(-GRID_SIZE / 2, -GRID_SIZE / 2);

    // X marks the spot
    ctx.fillStyle = COLORS.death;
    ctx.fillRect(2*s, 2*s, 6*s, 6*s);
    ctx.fillStyle = '#000000';
    ctx.fillRect(3*s, 4*s, 4*s, 2*s);
    ctx.fillRect(4*s, 3*s, 2*s, 4*s);

    ctx.restore();
}

// Draw car
function drawCar(obj) {
    const s = GRID_SIZE / 10;
    let color;

    switch (obj.type) {
        case 'car1': color = COLORS.car1; break;
        case 'car2': color = COLORS.car2; break;
        case 'car3': color = COLORS.car3; break;
        default: color = COLORS.car1;
    }

    ctx.fillStyle = color;
    ctx.fillRect(obj.x + s, obj.y + 2*s, obj.width - 2*s, 6*s);

    // Windshield
    ctx.fillStyle = '#87ceeb';
    if (obj.speed > 0) {
        ctx.fillRect(obj.x + obj.width - 3*s, obj.y + 3*s, 2*s, 4*s);
    } else {
        ctx.fillRect(obj.x + s, obj.y + 3*s, 2*s, 4*s);
    }

    // Wheels
    ctx.fillStyle = '#000000';
    ctx.fillRect(obj.x + 2*s, obj.y + s, 2*s, 2*s);
    ctx.fillRect(obj.x + 2*s, obj.y + 7*s, 2*s, 2*s);
    ctx.fillRect(obj.x + obj.width - 4*s, obj.y + s, 2*s, 2*s);
    ctx.fillRect(obj.x + obj.width - 4*s, obj.y + 7*s, 2*s, 2*s);
}

// Draw truck
function drawTruck(obj) {
    const s = GRID_SIZE / 10;

    // Cargo area
    ctx.fillStyle = COLORS.truck;
    ctx.fillRect(obj.x + s, obj.y + 2*s, obj.width - 4*s, 6*s);

    // Cab
    ctx.fillStyle = '#cc0000';
    if (obj.speed > 0) {
        ctx.fillRect(obj.x + obj.width - 4*s, obj.y + 2*s, 3*s, 6*s);
    } else {
        ctx.fillRect(obj.x + s, obj.y + 2*s, 3*s, 6*s);
    }

    // Wheels
    ctx.fillStyle = '#000000';
    ctx.fillRect(obj.x + 2*s, obj.y + s, 2*s, 2*s);
    ctx.fillRect(obj.x + 2*s, obj.y + 7*s, 2*s, 2*s);
    ctx.fillRect(obj.x + obj.width - 4*s, obj.y + s, 2*s, 2*s);
    ctx.fillRect(obj.x + obj.width - 4*s, obj.y + 7*s, 2*s, 2*s);
}

// Draw log
function drawLog(obj) {
    const s = GRID_SIZE / 10;

    ctx.fillStyle = COLORS.log;
    ctx.fillRect(obj.x, obj.y + 2*s, obj.width, 6*s);

    // Wood grain
    ctx.fillStyle = COLORS.logDark;
    for (let i = 0; i < obj.width; i += GRID_SIZE) {
        ctx.fillRect(obj.x + i + 2*s, obj.y + 3*s, s, 4*s);
        ctx.fillRect(obj.x + i + 6*s, obj.y + 2*s, s, 2*s);
    }

    // End caps
    ctx.fillStyle = COLORS.logDark;
    ctx.fillRect(obj.x, obj.y + 2*s, 2*s, 6*s);
    ctx.fillRect(obj.x + obj.width - 2*s, obj.y + 2*s, 2*s, 6*s);
}

// Draw turtles
function drawTurtles(obj) {
    const s = GRID_SIZE / 10;
    const turtleWidth = GRID_SIZE * 0.9;
    const count = Math.floor(obj.width / GRID_SIZE);

    for (let i = 0; i < count; i++) {
        const tx = obj.x + i * GRID_SIZE + (GRID_SIZE - turtleWidth) / 2;

        // Shell
        ctx.fillStyle = COLORS.turtle;
        ctx.fillRect(tx + s, obj.y + 2*s, 8*s, 6*s);

        // Shell pattern
        ctx.fillStyle = COLORS.turtleShell;
        ctx.fillRect(tx + 3*s, obj.y + 3*s, 4*s, 4*s);

        // Head
        ctx.fillStyle = COLORS.turtleDark;
        ctx.fillRect(tx + 3*s, obj.y + s, 4*s, 2*s);

        // Flippers
        ctx.fillRect(tx, obj.y + 3*s, 2*s, 2*s);
        ctx.fillRect(tx + 8*s, obj.y + 3*s, 2*s, 2*s);
        ctx.fillRect(tx, obj.y + 5*s, 2*s, 2*s);
        ctx.fillRect(tx + 8*s, obj.y + 5*s, 2*s, 2*s);
    }
}

// Draw home slots
function drawHomeSlots() {
    for (const slot of homeSlots) {
        if (slot.filled) {
            // Draw small frog in slot
            ctx.fillStyle = COLORS.homeFilled;
            ctx.fillRect(slot.x + 5, slot.y + 5, slot.width - 10, slot.height - 10);
        } else {
            // Draw empty slot
            ctx.fillStyle = COLORS.homeSlot;
            ctx.fillRect(slot.x, slot.y, slot.width, slot.height);

            // Lily pad hint
            ctx.fillStyle = '#1e5a3a';
            ctx.beginPath();
            ctx.arc(slot.x + slot.width / 2, slot.y + slot.height / 2, 12, 0, Math.PI * 2);
            ctx.fill();
        }
    }
}

// Draw background
function drawBackground() {
    // Water area (rows 0-5)
    ctx.fillStyle = COLORS.water;
    ctx.fillRect(0, 0, WIDTH, 6 * GRID_SIZE);

    // Home area with plants
    ctx.fillStyle = COLORS.grass;
    ctx.fillRect(0, 0, WIDTH, GRID_SIZE);

    // Median (row 6)
    ctx.fillStyle = COLORS.median;
    ctx.fillRect(0, 6 * GRID_SIZE, WIDTH, GRID_SIZE);

    // Road (rows 7-11)
    ctx.fillStyle = COLORS.road;
    ctx.fillRect(0, 7 * GRID_SIZE, WIDTH, 5 * GRID_SIZE);

    // Road lines
    ctx.fillStyle = '#ffff00';
    for (let row = 7; row < 12; row++) {
        for (let x = 0; x < WIDTH; x += 60) {
            ctx.fillRect(x, row * GRID_SIZE + GRID_SIZE / 2 - 2, 30, 4);
        }
    }

    // Start area (row 12)
    ctx.fillStyle = COLORS.grass;
    ctx.fillRect(0, 12 * GRID_SIZE, WIDTH, GRID_SIZE);
}

// Draw UI
function drawUI() {
    const uiY = GAME_HEIGHT;

    ctx.fillStyle = '#000000';
    ctx.fillRect(0, uiY, WIDTH, UI_HEIGHT);

    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 20px monospace';
    ctx.textAlign = 'left';
    ctx.fillText(`SCORE: ${score}`, 20, uiY + 30);
    ctx.fillText(`HI: ${highScore}`, 200, uiY + 30);
    ctx.fillText(`LEVEL: ${level}`, 350, uiY + 30);

    // Lives
    ctx.fillText('LIVES:', 500, uiY + 30);
    for (let i = 0; i < lives; i++) {
        drawFrog(580 + i * 35, uiY + 8, 'up');
    }
}

// Draw start screen
function drawStartScreen() {
    ctx.fillStyle = '#000000';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    ctx.fillStyle = COLORS.frog;
    ctx.font = 'bold 60px monospace';
    ctx.textAlign = 'center';
    ctx.fillText('FROGGER', WIDTH / 2, 150);

    // Draw a big frog
    ctx.save();
    ctx.translate(WIDTH / 2 - 80, 200);
    ctx.scale(4, 4);
    drawFrog(0, 0, 'up');
    ctx.restore();

    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 24px monospace';
    ctx.fillText('PRESS SPACE TO START', WIDTH / 2, 420);

    ctx.font = '18px monospace';
    ctx.fillText('Use ARROW KEYS or WASD to move', WIDTH / 2, 480);
    ctx.fillText('Cross the road and river to reach home!', WIDTH / 2, 510);

    if (highScore > 0) {
        ctx.fillStyle = COLORS.car2;
        ctx.fillText(`HIGH SCORE: ${highScore}`, WIDTH / 2, 560);
    }
}

// Draw game over screen
function drawGameOver() {
    ctx.fillStyle = 'rgba(0, 0, 0, 0.8)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    ctx.fillStyle = COLORS.death;
    ctx.font = 'bold 50px monospace';
    ctx.textAlign = 'center';
    ctx.fillText('GAME OVER', WIDTH / 2, HEIGHT / 2 - 50);

    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 30px monospace';
    ctx.fillText(`FINAL SCORE: ${score}`, WIDTH / 2, HEIGHT / 2 + 20);

    if (score >= highScore && score > 0) {
        ctx.fillStyle = COLORS.car2;
        ctx.fillText('NEW HIGH SCORE!', WIDTH / 2, HEIGHT / 2 + 70);
    }

    ctx.fillStyle = COLORS.text;
    ctx.font = '24px monospace';
    ctx.fillText('PRESS SPACE TO PLAY AGAIN', WIDTH / 2, HEIGHT / 2 + 130);
}

// Draw level complete
function drawLevelComplete() {
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    ctx.fillStyle = COLORS.frog;
    ctx.font = 'bold 40px monospace';
    ctx.textAlign = 'center';
    ctx.fillText(`LEVEL ${level} COMPLETE!`, WIDTH / 2, HEIGHT / 2 - 20);

    ctx.fillStyle = COLORS.text;
    ctx.font = 'bold 24px monospace';
    ctx.fillText(`SCORE: ${score}`, WIDTH / 2, HEIGHT / 2 + 30);
}

// Main draw function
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
    ctx.fillStyle = '#000000';
    ctx.fillRect(0, 0, canvasWidth, canvasHeight);

    // Apply scaling transform
    ctx.save();
    ctx.translate(offsetX, offsetY);
    ctx.scale(scale, scale);

    if (gameState === STATE.START) {
        drawStartScreen();
        ctx.restore();
        return;
    }

    // Draw game
    drawBackground();
    drawHomeSlots();

    // Draw river objects
    for (const r of riverObjects) {
        if (r.type === 'log') {
            drawLog(r);
        } else {
            drawTurtles(r);
        }
    }

    // Draw vehicles
    for (const v of vehicles) {
        if (v.type === 'truck') {
            drawTruck(v);
        } else {
            drawCar(v);
        }
    }

    // Draw frog
    if (gameState === STATE.DYING) {
        drawDeathFrog(frog.x, frog.y);
    } else if (gameState !== STATE.GAME_OVER) {
        drawFrog(frog.x, frog.y, frog.direction);
    }

    drawUI();

    if (gameState === STATE.GAME_OVER) {
        drawGameOver();
    } else if (gameState === STATE.LEVEL_COMPLETE) {
        drawLevelComplete();
    }

    // Restore transform
    ctx.restore();
}

// Input handling
canvas.addEventListener('keydown', (e) => {
    keys[e.key] = true;

    if (e.key === ' ') {
        if (gameState === STATE.START || gameState === STATE.GAME_OVER) {
            startGame();
        }
    }
});

canvas.addEventListener('keyup', (e) => {
    keys[e.key] = false;
});

// Game loop
function gameLoop(timestamp) {
    const deltaTime = timestamp - lastTime;
    lastTime = timestamp;
    currentTime = timestamp;

    // Cap delta time to avoid huge jumps
    const clampedDelta = Math.min(deltaTime, 50);

    update(clampedDelta);
    draw();

    requestAnimationFrame(gameLoop);
}

// Start
console.log('Frogger loaded! Press SPACE to start.');
requestAnimationFrame(gameLoop);
