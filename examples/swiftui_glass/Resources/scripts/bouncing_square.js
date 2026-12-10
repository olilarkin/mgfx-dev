// A red square bouncing off the canvas edges.
// Change the size, speed, or colors; edits apply live.
const squareSize = 80;
const speedX = 240; // pixels per second
const speedY = 180;

// Fold the distance back at each edge, including after a long frame or resize.
function bounce(distance, limit) {
  if (limit <= 0) return 0;
  const position = distance % (limit * 2);
  return position <= limit ? position : limit * 2 - position;
}

function draw(milliseconds) {
  const w = canvas.width;
  const h = canvas.height;
  const size = Math.min(squareSize, w, h);
  const seconds = milliseconds / 1000;
  const x = bounce(seconds * speedX, w - size);
  const y = bounce(seconds * speedY, h - size);

  ctx.fillStyle = '#101e38';
  ctx.fillRect(0, 0, w, h);
  ctx.fillStyle = '#ff0000';
  ctx.fillRect(x, y, size, size);

  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
