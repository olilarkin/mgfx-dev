// The same design object (or JSON text) accepted by the native knob designer.
const design = {
    procedural: {numTeeth: 24, toothDepth: 0.06, capRadius: 0.74, pointer: 2,
                 pointerSize: 0.44, pointerInset: 0.24, cornerRadius: 0.03},
    body: {preset: 1}, cap: {preset: 2}, detailColor: 0xff202328, showArc: true
};
const knob = mgfx.root.createMorphologyKnob({x: 40, y: 40, w: 240, h: 240, design});
knob.value = 0.65;
const twin = mgfx.root.createMorphologyKnob({x: 320, y: 40, w: 240, h: 240});
twin.setDesign({...design, cap: {preset: 7}, detail: {preset: 11}});
twin.value = knob.value;
knob.onValueChange = value => { twin.value = value; };
twin.onValueChange = value => { knob.value = value; };
function draw() {
    ctx.fillStyle = '#e5e5e2';
    ctx.fillRect(0, 0, ctx.canvas.width, ctx.canvas.height);
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
