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
      for (let j = 0; j <= 144; j++) {
        const x = j / 144;
        const y = .5 + .21 * Math.sin(4*x + phase + .8*u)
          + .13 * Math.cos(7*x - t*1.35 + band + 1.6*u)
          + .055 * Math.sin(12*x + phase + u*2.7);
        if (!j) ctx.moveTo(0, h*y);
        else ctx.lineTo(w*x, h*y);
      }
      ctx.stroke();
    }
  }
  ctx.globalAlpha = 1;
  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
