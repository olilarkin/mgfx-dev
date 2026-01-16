// Skia Logo Demo
// Draws the official Skia wordmark logo (from skia_demo.cpp)

function drawSkiaLogo(scale) {
    ctx.save();

    const rgb = ['#E94037', '#70BF4F', '#465BA6']; // Red, Green, Blue
    const lettering = '#292929';

    // Scale the logo
    const logoScale = scale * 0.363;
    ctx.scale(logoScale, logoScale);

    // Draw colored bars (the "i")
    ctx.fillStyle = rgb[1]; // Green
    ctx.fillRect(326.0, 82.25, 17.9, 166.95);

    ctx.fillStyle = rgb[0]; // Red
    ctx.fillRect(310.2, 82.25, 16.8, 166.95);

    ctx.fillStyle = rgb[2]; // Blue
    ctx.fillRect(342.9, 82.25, 15.97, 166.95);

    // Draw dot above "i"
    ctx.fillStyle = lettering;
    ctx.beginPath();
    ctx.arc(335.355, 45.965, 29.25, 0, Math.PI * 2);
    ctx.fill();

    // Draw 'S' path
    ctx.beginPath();
    ctx.moveTo(34.63, 100.63);
    ctx.bezierCurveTo(44.38, 88.57, 59.87, 82.86, 74.88, 81.2);
    ctx.bezierCurveTo(97.4, 78.5, 120.27, 83.25, 140.87, 92.37);
    ctx.lineTo(127.12, 127.14);
    ctx.bezierCurveTo(113.55, 121.16, 99.04, 115.9, 83.98, 116.56);
    ctx.bezierCurveTo(78.86, 116.75, 72.88, 118.54, 70.71, 123.69);
    ctx.bezierCurveTo(68.62, 128.43, 71.52, 133.68, 75.58, 136.27);
    ctx.bezierCurveTo(91.49, 146.66, 110.67, 151.38, 125.46, 163.6);
    ctx.bezierCurveTo(132.35, 169.11, 137.33, 176.9, 139.36, 185.49);
    ctx.bezierCurveTo(142.55, 199.14, 140.94, 214.31, 133.13, 226.17);
    ctx.bezierCurveTo(126.23, 236.96, 114.82, 244.16, 102.75, 247.89);
    ctx.bezierCurveTo(87.95, 252.51, 72.16, 252.21, 56.88, 250.78);
    ctx.bezierCurveTo(45.54, 249.72, 34.64, 246.05, 24.32, 241.36);
    ctx.lineTo(24.25, 201.1);
    ctx.bezierCurveTo(38.23, 208.15, 53.37, 213.15, 68.98, 214.75);
    ctx.bezierCurveTo(75.42, 215.25, 82.17, 215.63, 88.31, 213.27);
    ctx.bezierCurveTo(92.84, 211.53, 96.4, 206.93, 95.86, 201.93);
    ctx.bezierCurveTo(95.64, 196.77, 91.1, 193.38, 87.03, 190.99);
    ctx.bezierCurveTo(71.96, 182.67, 54.94, 177.66, 41.5, 166.57);
    ctx.bezierCurveTo(33.19, 159.73, 27.51, 149.8, 26.1, 139.11);
    ctx.bezierCurveTo(24.09, 125.88, 25.91, 111.25, 34.63, 100.63);
    ctx.fill();

    // Draw 'K' path
    ctx.beginPath();
    ctx.moveTo(160.82, 82.85);
    ctx.lineTo(206.05, 82.85);
    ctx.lineTo(206.05, 155.15);
    ctx.lineTo(254.83, 82.84);
    ctx.lineTo(304.01, 82.85);
    ctx.lineTo(251.52, 157.27);
    ctx.lineTo(303.09, 249.42);
    ctx.lineTo(252.28, 249.4);
    ctx.lineTo(219.18, 185.75);
    ctx.lineTo(206.23, 193.45);
    ctx.lineTo(206.05, 249.42);
    ctx.lineTo(160.82, 249.42);
    ctx.lineTo(160.82, 82.85);
    ctx.fill();

    // Draw 'A' path
    ctx.beginPath();
    ctx.moveTo(426.45, 218.16);
    ctx.lineTo(480.705, 218.16);
    ctx.lineTo(489.31, 249.4);
    ctx.lineTo(538.54, 249.42);
    ctx.lineTo(483.56, 82.18);
    ctx.lineTo(423.43, 82.17);
    ctx.lineTo(369.13, 249.42);
    ctx.lineTo(418.5, 249.47);
    ctx.lineTo(453.75, 109.83);
    ctx.lineTo(471.77, 181.28);
    ctx.lineTo(430.5, 181.28);
    ctx.fill();

    // Draw triangle below
    ctx.beginPath();
    ctx.moveTo(362.64, 257.32);
    ctx.lineTo(335.292, 293.392);
    ctx.lineTo(307.8, 257.48);
    ctx.closePath();
    ctx.fill();

    // Draw line with gradient
    const gradient = ctx.createLinearGradient(160.0, 290.0, 341.0, 290.0);
    gradient.addColorStop(0, 'rgba(86, 86, 86, 0.19)');
    gradient.addColorStop(1, '#565656');
    ctx.fillStyle = gradient;
    ctx.beginPath();
    ctx.roundRect(138.0, 291.0, 203.0, 9.0, 5);
    ctx.fill();

    ctx.restore();
}

let animationTime = 0;

function draw(timestamp) {
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;

    // White background fills entire canvas
    ctx.fillStyle = '#ffffff';
    ctx.fillRect(0, 0, width, height);

    // Calculate scale to fit logo in canvas with some padding
    const scale = Math.min(width / 220, height / 140) * 0.8;

    // Center the logo
    const logoWidth = 550 * 0.363 * scale;
    const logoHeight = 310 * 0.363 * scale;
    const x = (width - logoWidth) / 2;
    const y = (height - logoHeight) / 2 - 20;

    ctx.save();
    ctx.translate(x, y);
    drawSkiaLogo(scale);
    ctx.restore();

    // Animated circle
    animationTime += 0.016;
    const radius = 30 + 10 * Math.sin(animationTime * 2);
    const cx = width / 2 + 150 * Math.cos(animationTime);
    const cy = height - 60;

    ctx.beginPath();
    ctx.arc(cx, cy, radius, 0, Math.PI * 2);
    ctx.fillStyle = 'rgba(70, 130, 180, 0.8)';
    ctx.fill();

    requestAnimationFrame(draw);
}

console.log('Skia logo demo starting...');
requestAnimationFrame(draw);
