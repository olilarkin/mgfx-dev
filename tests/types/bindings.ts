// Compile only. Each @ts-expect-error must trigger an error in strict mode.
const rate = mgfx.param("rate", { default: 2, min: 1, max: 4 });
const simulation = mgfx.state("simulation", () => ({ positions: new Float32Array(10) }));
simulation.positions[0] = rate.value;
// @ts-expect-error the return type is inferred from the initializer
simulation.positions = "bad";
// @ts-expect-error state needs a lazy initializer
mgfx.state("simulation", {});
mgfx.params.apply({rate: rate.value});
// @ts-expect-error numeric parameters require numbers
rate.value = "bad";
const gradient = ctx.createLinearGradient(0, 0, canvas.width, canvas.height);
gradient.addColorStop(0.5, Theme.accent);
ctx.strokeStyle = gradient;
const path = new Path2D();
path.addPolygon([[0, 0], [10, 0], [10, 10]]);
const outline = path.strokeToFill(2, "round");
if (outline) ctx.fill(outline);
const shader = new RuntimeShader("half4 main(float2 p) { return half4(1); }");
shader.setUniform("time", performance.now()).drawFullscreen();
ctx.fillWithShader(shader, path);
const image = new Image();
ctx.drawImage(image, 0, 0);
ctx.drawImage(image, 0, 0, 40, 30);
ctx.drawImage(image, 0, 0, 40, 30, 0, 0, 80, 60);
// @ts-expect-error Only complete drawImage overloads are accepted.
ctx.drawImage(image, 0, 0, 40);
// @ts-expect-error The native overlay has a smaller drawing API.
overlayCtx.fillWithShader(shader, path);
// @ts-expect-error The main canvas size is read-only.
canvas.width = 20;
// @ts-expect-error No browser DOM is installed in this runtime.
document.createElement("video");

const handle = canvas.addEventListener("keydown", event => {
    if (!event.repeat) console.log(event.key.toLowerCase());
    // @ts-expect-error Pointer coordinates do not exist on a keyboard event.
    console.log(event.clientX);
});
canvas.removeEventListener("keydown", handle);
canvas.addEventListener("wheel", event => ctx.rotate(event.deltaY / 100));
window.addEventListener("gamepadbuttondown", event => event.gamepad?.setLED(0, 0, 255));
navigator.attachVirtualGamepad()?.setAxis("leftx", 0.5);
window.addEventListener("devicemotion", event => {
    // @ts-expect-error The values are null without a sensor.
    event.accelerationIncludingGravity.x;
    ctx.translate(event.accelerationIncludingGravity?.x ?? 0, 0);
});
window.ondeviceorientation = event => ctx.rotate(event.gamma ?? 0);
window.dispatchEvent(new DeviceMotionEvent("devicemotion", { accelerationIncludingGravity: { x: 1, y: 0, z: 9 } }));
DeviceMotionEvent.requestPermission().then(result => result === "granted");
const knob = mgfx.root.createKnob({ x: 10, y: 10, paramIndex: 2 });
knob.onValueChange = (value, widget) => {
    widget.name = value.toFixed(2);
    // @ts-expect-error Values are numeric.
    widget.value = "loud";
};
mgfx.root.createScope().pushSamples(new Float32Array(128));
// @ts-expect-error Knobs have no scope methods.
knob.pushSamples([0]);
const secondary = mgfx.createWindow({ width: 400, title: "Meter" });
// @ts-expect-error Window creation can fail.
secondary.show();
secondary?.onResize((w, h) => console.log(w * h));
mgfx.clock.setTempo(120);
const phase: number = mgfx.clock.capture().phase;
new FrameCapture().captureFrame({ mimeType: "image/png" }).then(frame => console.log(frame.dataURL));
setImGuiRender(() => { knob.value = imgui.sliderFloat("Gain", knob.value, 0, 1); });

async function optionalFeatures() {
    if (typeof VideoPlayer !== "undefined") {
        const movie = new VideoPlayer();
        if (movie.open("intro.mp4", false) && movie.update()) ctx.drawImage(movie.frame, 0, 0);
        movie.close();
    }
    if (navigator.requestMIDIAccess) {
        const midi = await navigator.requestMIDIAccess();
        for (const input of midi.inputs.values()) {
            input.onmidimessage = event => console.log(event.data[0]);
        }
    }
    if (navigator.gpu) {
        const adapter = await navigator.gpu.requestAdapter({featureLevel: "compatibility"});
        const device = await adapter.requestDevice({requiredFeatures: adapter.features});
        const module = device.createShaderModule({code: ""});
        device.createRenderPipeline({
            vertex: {module},
            fragment: {module, targets: [null, {format: "rgba8unorm", writeMask: GPUColorWrite.RED}]}
        });
        const diagnostics = await module.getCompilationInfo();
        for (const message of diagnostics.messages) {
            const severity: GPUCompilationMessageType = message.type;
            console.log(severity, message.message, message.lineNum, message.linePos, message.offset, message.length);
        }
        device.pushErrorScope("validation");
        // @ts-expect-error Unsupported error filter.
        device.pushErrorScope("warning");
        const target = createOffscreen3DTexture(256, 256);
        if (target) ctx.drawImage(target, 0, 0);
        const encoder = device.createCommandEncoder();
        target?.beginRenderPass(encoder)?.end();
        const volume = device.createTexture({
            size: [4, 4, 3], dimension: "3d", format: "rgba8unorm", usage: GPUTextureUsage.RENDER_ATTACHMENT
        });
        if (volume) encoder.beginRenderPass({colorAttachments: [
            {view: volume.createView(), depthSlice: 0, loadOp: "clear", storeOp: "store"}
        ]}).end();
        device.queue.submit([encoder.finish()]);
        const error = await device.popErrorScope();
        if (error instanceof GPUValidationError) console.log(error.message);
    }
    if (typeof AudioContext !== "undefined") {
        const audio = new AudioContext();
        const osc = audio.createOscillator();
        osc.frequency.setValueAtTime(440, audio.currentTime);
        osc.connect(audio.createGain()).connect(audio.destination);
        if (typeof ResonanceAudio !== "undefined") {
            const scene = new ResonanceAudio(audio, {ambisonicOrder: 3, profile: "direct", listenerPosition: [0, 1.6, 0]});
            scene.output.connect(audio.destination);
            scene.setRoomProperties({width: 8, height: 3, depth: 6}, {down: "grass"}, {reverbTime: 1.5});
            const source = scene.createSource({position: new Float32Array([1, 0, -2]), rolloff: "linear"});
            osc.connect(source.input);
            source.setFromMatrix({elements: new Float32Array(16)});
        }
    }
}
