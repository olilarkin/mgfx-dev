// Starter sketch for the browser runtime: a ring of dots that follows the pointer.
let targetX = canvas.width / 2, targetY = canvas.height / 2;
let x = targetX, y = targetY;

addEventListener('mousemove', (event) => {
  targetX = event.clientX;
  targetY = event.clientY;
});

function draw(ms) {
  x += (targetX - x) * 0.1;
  y += (targetY - y) * 0.1;
  ctx.fillStyle = '#101820';
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  for (let i = 0; i < 12; i++) {
    const angle = i / 12 * Math.PI * 2 + ms / 1500;
    ctx.fillStyle = `hsl(${i * 30}, 80%, 65%)`;
    ctx.beginPath();
    ctx.arc(x + Math.cos(angle) * 80, y + Math.sin(angle) * 80, 12, 0, Math.PI * 2);
    ctx.fill();
  }
  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
