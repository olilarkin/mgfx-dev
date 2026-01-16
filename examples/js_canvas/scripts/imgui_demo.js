// ImGui Demo - Demonstrates JavaScript ImGui bindings
// ImGui controls directly modify the canvas background rendering

// === Background Settings (controlled by ImGui) ===
let bgColor1 = [0.10, 0.10, 0.18];  // Top gradient color
let bgColor2 = [0.09, 0.13, 0.24];  // Bottom gradient color
let gridColor = [0.4, 0.4, 0.6];    // Grid line color
let gridOpacity = 0.15;
let gridSize = 40;
let gridSpeed = 0.02;
let showGrid = true;
let showStars = true;
let starCount = 100;
let starSpeed = 0.5;

// === Shape Settings ===
let showShapes = true;
let shapeCount = 5;
let shapeSize = 60;
let shapeColor = [0.3, 0.5, 1.0, 0.3];
let shapeSpeed = 0.001;
let shapeType = 0;  // 0=circles, 1=squares, 2=triangles

// === Title Settings ===
let titleText = "ImGui Demo";
let titleColor = [1.0, 1.0, 1.0];
let titleSize = 32;
let showTitle = true;

// === Window State ===
let showSettingsWindow = true;
let showShapesWindow = false;

// Animation
let animationTime = 0;

// Star positions (generated once)
let stars = [];
for (let i = 0; i < 200; i++) {
    stars.push({
        x: Math.random(),
        y: Math.random(),
        size: Math.random() * 2 + 1,
        speed: Math.random() * 0.5 + 0.5
    });
}

// Helper: convert [r,g,b] (0-1) to CSS color
function rgb(c, alpha = 1) {
    const r = Math.round(c[0] * 255);
    const g = Math.round(c[1] * 255);
    const b = Math.round(c[2] * 255);
    return alpha < 1 ? `rgba(${r},${g},${b},${alpha})` : `rgb(${r},${g},${b})`;
}

// Background pattern
function drawBackground(t) {
    const w = canvas.width;
    const h = canvas.height;

    // Gradient background
    const grad = ctx.createLinearGradient(0, 0, 0, h);
    grad.addColorStop(0, rgb(bgColor1));
    grad.addColorStop(1, rgb(bgColor2));
    ctx.fillStyle = grad;
    ctx.fillRect(0, 0, w, h);

    // Stars
    if (showStars) {
        ctx.fillStyle = '#ffffff';
        for (let i = 0; i < Math.min(starCount, stars.length); i++) {
            const star = stars[i];
            const x = ((star.x * w + t * starSpeed * star.speed) % (w + 20)) - 10;
            const y = star.y * h;
            const twinkle = 0.5 + 0.5 * Math.sin(t * 0.005 + i);
            ctx.globalAlpha = twinkle * 0.8;
            ctx.beginPath();
            ctx.arc(x, y, star.size, 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.globalAlpha = 1;
    }

    // Animated grid pattern
    if (showGrid) {
        ctx.strokeStyle = rgb(gridColor, gridOpacity);
        ctx.lineWidth = 1;
        const offset = (t * gridSpeed) % gridSize;

        ctx.beginPath();
        for (let x = -gridSize + offset; x < w + gridSize; x += gridSize) {
            ctx.moveTo(x, 0);
            ctx.lineTo(x, h);
        }
        for (let y = -gridSize + offset; y < h + gridSize; y += gridSize) {
            ctx.moveTo(0, y);
            ctx.lineTo(w, y);
        }
        ctx.stroke();
    }

    // Floating shapes
    if (showShapes) {
        ctx.fillStyle = rgb(shapeColor, shapeColor[3]);
        for (let i = 0; i < shapeCount; i++) {
            const angle = t * shapeSpeed + (i * Math.PI * 2 / shapeCount);
            const radius = Math.min(w, h) * 0.3;
            const x = w / 2 + Math.cos(angle) * radius;
            const y = h / 2 + Math.sin(angle * 0.7) * radius * 0.5 + 50;
            const size = shapeSize * (0.8 + 0.2 * Math.sin(t * 0.002 + i));

            ctx.save();
            ctx.translate(x, y);
            ctx.rotate(angle);

            if (shapeType === 0) {
                // Circles
                ctx.beginPath();
                ctx.arc(0, 0, size / 2, 0, Math.PI * 2);
                ctx.fill();
            } else if (shapeType === 1) {
                // Squares
                ctx.fillRect(-size / 2, -size / 2, size, size);
            } else {
                // Triangles
                ctx.beginPath();
                ctx.moveTo(0, -size / 2);
                ctx.lineTo(size / 2, size / 2);
                ctx.lineTo(-size / 2, size / 2);
                ctx.closePath();
                ctx.fill();
            }

            ctx.restore();
        }
    }

    // Title
    if (showTitle) {
        ctx.font = `bold ${titleSize}px sans-serif`;
        ctx.fillStyle = rgb(titleColor);
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';

        // Shadow
        ctx.fillStyle = 'rgba(0,0,0,0.5)';
        ctx.fillText(titleText, w / 2 + 2, 50 + 2);

        // Main text
        ctx.fillStyle = rgb(titleColor);
        ctx.fillText(titleText, w / 2, 50);

        ctx.font = '14px sans-serif';
        ctx.fillStyle = '#888888';
        ctx.fillText('Adjust settings with ImGui controls', w / 2, 80);
    }
}

// Main render loop
function draw(t) {
    animationTime = t;
    drawBackground(t);
    requestAnimationFrame(draw);
}

// ImGui rendering - controls modify the canvas background
setImGuiRender(function() {
    // Main settings window
    if (showSettingsWindow) {
        imgui.setNextWindowPos(20, 100, imgui.Cond.FirstUseEver);
        imgui.setNextWindowSize(320, 450, imgui.Cond.FirstUseEver);

        if (imgui.begin('Background Settings')) {
            // Background colors
            if (imgui.collapsingHeader('Background')) {
                bgColor1 = imgui.colorEdit3('Top Color', bgColor1);
                bgColor2 = imgui.colorEdit3('Bottom Color', bgColor2);

                imgui.spacing();
                if (imgui.button('Preset: Night')) {
                    bgColor1 = [0.05, 0.05, 0.15];
                    bgColor2 = [0.0, 0.0, 0.05];
                }
                imgui.sameLine();
                if (imgui.button('Preset: Sunset')) {
                    bgColor1 = [0.4, 0.2, 0.3];
                    bgColor2 = [0.15, 0.05, 0.1];
                }
                imgui.sameLine();
                if (imgui.button('Preset: Ocean')) {
                    bgColor1 = [0.0, 0.2, 0.3];
                    bgColor2 = [0.0, 0.05, 0.15];
                }
            }

            // Stars
            if (imgui.collapsingHeader('Stars')) {
                showStars = imgui.checkbox('Show Stars', showStars);
                if (showStars) {
                    starCount = imgui.sliderInt('Star Count', starCount, 0, 200);
                    starSpeed = imgui.sliderFloat('Star Speed', starSpeed, 0, 2);
                }
            }

            // Grid settings
            if (imgui.collapsingHeader('Grid')) {
                showGrid = imgui.checkbox('Show Grid', showGrid);
                if (showGrid) {
                    gridColor = imgui.colorEdit3('Grid Color', gridColor);
                    gridOpacity = imgui.sliderFloat('Grid Opacity', gridOpacity, 0, 0.5);
                    gridSize = imgui.sliderInt('Grid Size', gridSize, 10, 100);
                    gridSpeed = imgui.sliderFloat('Grid Speed', gridSpeed, 0, 0.1);
                }
            }

            // Title settings
            if (imgui.collapsingHeader('Title')) {
                showTitle = imgui.checkbox('Show Title', showTitle);
                if (showTitle) {
                    titleText = imgui.inputText('Text', titleText, 32);
                    titleColor = imgui.colorEdit3('Title Color', titleColor);
                    titleSize = imgui.sliderInt('Font Size', titleSize, 16, 64);
                }
            }

            imgui.separator();
            showShapesWindow = imgui.checkbox('Show Shapes Window', showShapesWindow);

            imgui.spacing();
            if (imgui.button('Reset All Settings', 280, 25)) {
                bgColor1 = [0.10, 0.10, 0.18];
                bgColor2 = [0.09, 0.13, 0.24];
                gridColor = [0.4, 0.4, 0.6];
                gridOpacity = 0.15;
                gridSize = 40;
                gridSpeed = 0.02;
                showGrid = true;
                showStars = true;
                starCount = 100;
                starSpeed = 0.5;
                showShapes = true;
                shapeCount = 5;
                shapeSize = 60;
                shapeColor = [0.3, 0.5, 1.0, 0.3];
                shapeSpeed = 0.001;
                shapeType = 0;
                titleText = "ImGui Demo";
                titleColor = [1.0, 1.0, 1.0];
                titleSize = 32;
                showTitle = true;
            }
        }
        imgui.end();
    }

    // Shapes window
    if (showShapesWindow) {
        imgui.setNextWindowPos(360, 100, imgui.Cond.FirstUseEver);
        imgui.setNextWindowSize(280, 300, imgui.Cond.FirstUseEver);

        if (imgui.begin('Floating Shapes')) {
            showShapes = imgui.checkbox('Show Shapes', showShapes);

            if (showShapes) {
                imgui.separator();

                shapeType = imgui.combo('Shape Type', shapeType, [
                    'Circles',
                    'Squares',
                    'Triangles'
                ]);

                shapeCount = imgui.sliderInt('Count', shapeCount, 1, 12);
                shapeSize = imgui.sliderInt('Size', shapeSize, 20, 150);
                shapeSpeed = imgui.sliderFloat('Rotation Speed', shapeSpeed, 0, 0.005);

                imgui.spacing();
                shapeColor = imgui.colorEdit4('Shape Color', shapeColor);

                imgui.spacing();
                imgui.separator();

                // Quick color presets
                imgui.text('Color Presets:');
                if (imgui.button('Blue')) shapeColor = [0.3, 0.5, 1.0, 0.3];
                imgui.sameLine();
                if (imgui.button('Red')) shapeColor = [1.0, 0.3, 0.3, 0.3];
                imgui.sameLine();
                if (imgui.button('Green')) shapeColor = [0.3, 1.0, 0.5, 0.3];

                if (imgui.button('Gold')) shapeColor = [1.0, 0.8, 0.2, 0.4];
                imgui.sameLine();
                if (imgui.button('Purple')) shapeColor = [0.7, 0.3, 1.0, 0.3];
                imgui.sameLine();
                if (imgui.button('Cyan')) shapeColor = [0.2, 0.9, 1.0, 0.3];
            }
        }
        imgui.end();
    }

    // Info overlay (top-left)
    imgui.setNextWindowPos(10, 10, imgui.Cond.Always);
    if (imgui.begin('##info', imgui.WindowFlags.NoTitleBar |
                              imgui.WindowFlags.NoResize |
                              imgui.WindowFlags.AlwaysAutoResize |
                              imgui.WindowFlags.NoMove |
                              imgui.WindowFlags.NoBackground)) {
        imgui.textColored([1, 1, 1, 0.7], 'Time: ' + (animationTime / 1000).toFixed(1) + 's');
        showSettingsWindow = imgui.checkbox('Settings', showSettingsWindow);
    }
    imgui.end();
});

// Start
requestAnimationFrame(draw);

console.log('ImGui Demo loaded!');
console.log('Interact with the ImGui windows to see the JavaScript bindings in action.');
