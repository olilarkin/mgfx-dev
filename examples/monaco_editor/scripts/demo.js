// Animated circle demo - edit and save to see changes!
let t = 0;

console.log('Demo script starting...');

function draw() {
    // Get dimensions each frame (canvas might change size)
    const fullWidth = ctx.canvas.width;
    const fullHeight = ctx.canvas.height;
    const width = fullWidth / 2;  // Right half only
    const height = fullHeight;

    // Debug on first frame
    if (t === 0) {
        console.log('First draw: fullWidth=' + fullWidth + ', fullHeight=' + fullHeight);
        console.log('Drawing area: ' + width + 'x' + height);
    }

    // Clear with dark background
    ctx.fillStyle = '#1e1e2e';
    ctx.fillRect(0, 0, width, height);

    // Draw animated circle in local coordinates
    ctx.fillStyle = '#f38ba8';
    ctx.beginPath();
    ctx.arc(
        width/2 + Math.cos(t) * 100,
        height/2 + Math.sin(t) * 100,
        50, 0, Math.PI * 2
    );
    ctx.fill();

    // Draw instructions
    ctx.fillStyle = '#cdd6f4';
    ctx.font = '16px sans-serif';
    ctx.fillText('Edit code on the left, Cmd+S to save', 20, 30);

    t += 0.02;
    requestAnimationFrame(draw);
}

console.log('Calling requestAnimationFrame...');
requestAnimationFrame(draw);
