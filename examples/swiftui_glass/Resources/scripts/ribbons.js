// RIBBONS — rendered by MGFX, edited in Monaco.
// Change the palette, ribbon count, or wave shape; edits apply live.
const colors = ['#7df9d0', '#6bb5ff', '#bd8cff', '#ff86bc'];
const ribbons = 28;

function draw(milliseconds) {
  const w = canvas.width;
  const h = canvas.height;
  const t = milliseconds / 1000;

  const background = ctx.createLinearGradient(0, 0, w, h);
  background.addColorStop(0, '#101e38');
  background.addColorStop(0.5, '#251e48');
  background.addColorStop(1, '#123d42');
  ctx.fillStyle = background;
  ctx.fillRect(0, 0, w, h);

  // Luminous ribbons flow behind the transparent editor.
  for (let i = 0; i < ribbons; i++) {
    ctx.strokeStyle = colors[i % colors.length];
    ctx.lineWidth = i % 4 === 0 ? 2.4 : 1.1;
    ctx.globalAlpha = 0.3 + 0.5 * (i / ribbons);
    ctx.beginPath();
    for (let step = 0; step <= 100; step++) {
      const x = step / 100 * w;
      const wave = Math.sin(x / w * 6 + t * 0.55 + i * 0.12);
      const ripple = Math.cos(x / w * 11 - t * 0.35 + i * 0.08);
      const y = h * 0.5 + wave * h * 0.22 + ripple * h * 0.08
              + (i - ribbons / 2) * h * 0.009;
      if (step === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    }
    ctx.stroke();
  }
  ctx.globalAlpha = 1;

  // Small orbiting lights make the live canvas easy to see through the code.
  for (let i = 0; i < 12; i++) {
    const angle = t * 0.2 + i * Math.PI / 6;
    const x = w * 0.5 + Math.cos(angle) * w * 0.34;
    const y = h * 0.5 + Math.sin(angle * 2) * h * 0.28;
    ctx.fillStyle = colors[i % colors.length];
    ctx.beginPath();
    ctx.arc(x, y, 3 + i % 3, 0, Math.PI * 2);
    ctx.fill();
  }
  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
