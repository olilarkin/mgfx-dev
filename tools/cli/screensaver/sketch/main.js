// Tidal silk — replace this module with your own MGFX Canvas2D sketch.
const colors = ['#41eec7', '#48bfff', '#a28cff', '#ff92bc'];
function draw(ms) {
  const w = canvas.width, h = canvas.height;
  const t = ms * 0.00032;
  ctx.fillStyle = '#050818';
  ctx.fillRect(0, 0, w, h);
  ctx.lineWidth = Math.max(.65, h / 1050);
  for (let band = 0; band < 4; band++) {
    ctx.strokeStyle = colors[band];
    for (let i = 0; i < 38; i++) {
      const u = i / 37, phase = t + band * 1.45;
      ctx.globalAlpha = .15 + .54 * Math.pow(1 - u, 3);
      ctx.beginPath();
      // Match the wave's height and slope at each cubic endpoint.
      const segments = 16, dx = w / (3 * segments);
      let controlY;
      for (let j = 0; j <= segments; j++) {
        const x = j / segments;
        const a = 4*x + phase + .8*u;
        const b = 7*x - t*1.35 + band + 1.6*u;
        const c = 12*x + phase + u*2.7;
        const y = h * (.5 + .21*Math.sin(a) + .13*Math.cos(b) + .055*Math.sin(c));
        const dy = h * (.84*Math.cos(a) - .91*Math.sin(b) + .66*Math.cos(c)) / (3 * segments);
        if (!j) ctx.moveTo(0, y);
        else ctx.bezierCurveTo(w*x - 2*dx, controlY, w*x - dx, y - dy, w*x, y);
        controlY = y + dy;
      }
      ctx.stroke();
    }
  }
  ctx.globalAlpha = 1;
  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
