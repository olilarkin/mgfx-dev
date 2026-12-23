// A 24 second loop, for test_typescript_loop in tests/cli_tools.py
import { orbit } from "./orbit";

const period = 24;

function draw(ms: number): void {
  // Wrap first, so that the end of the loop repeats its first frame exactly.
  const { x, y } = orbit((ms / 1000 % period) / period, canvas.width, canvas.height);
  ctx.fillStyle = "#101820";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  ctx.fillStyle = "#f2aa4c";
  ctx.fillRect(x - 20, y - 20, 40, 40);
  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
