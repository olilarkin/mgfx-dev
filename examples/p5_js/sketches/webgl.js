function setup() { createCanvas(400, 300, WEBGL); }
function draw() {
  background(25, 30, 50);
  normalMaterial();
  rotateX(0.6);
  rotateY(frameCount * 0.02);
  torus(90, 32);
}
