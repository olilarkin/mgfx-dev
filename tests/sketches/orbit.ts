export function orbit(turn: number, width: number, height: number): { x: number; y: number } {
  const angle = turn * 2 * Math.PI;
  return { x: width / 2 + Math.cos(angle) * width / 4, y: height / 2 + Math.sin(angle) * height / 4 };
}
