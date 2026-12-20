// Silent screen saver port of MGFX examples/typescript/mycelium.
// The host sets the preview flag before evaluating this bundle.
declare const myceliumPreview: boolean;
import { startCPU } from "./cpu";
import { layoutWord, maxSegments } from "./glyphs";
import { scenes, type Behaviour, type RGB } from "./scenes";
import { Score, type Strike } from "./score";
import { bloomScale, display, pulseCount, simulation } from "./shaders";

const agentCount = myceliumPreview ? 2 ** 18 : 2 ** 21;
const sceneSeconds = 18;
const stepsPerSecond = 60;

const speed = mgfx.param("speed", { default: 1, min: 0, max: 2 });
const glow = mgfx.param("glow", { default: 1, min: 0, max: 3 });
const shock = mgfx.param("shock", { default: 1, min: 0, max: 3 });
const volume = mgfx.param("volume", { default: 0, min: 0, max: 1 });
// Set to 1 when recording: every frame then advances 1/60 s, however long it took to draw.
const offline = mgfx.param("offline", { default: 0, min: 0, max: 1 });
mgfx.params.visible = false;

function must<T>(value: T | null | undefined, what: string): T {
    if (value == null) throw new Error(`Mycelium needs ${what}`);
    return value;
}

const mix = (a: number, b: number, t: number) => a + (b - a) * t;
const mixRGB = (a: RGB, b: RGB, t: number): RGB => [mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t)];

async function main() {
    const adapter = await must(navigator.gpu, "WebGPU").requestAdapter();
    const device = await adapter.requestDevice();
    const surface = must(canvas.getContext("webgpu"), "a WebGPU canvas");
    const format = must(navigator.gpu, "WebGPU").getPreferredCanvasFormat();
    surface.configure({ device, format });

    // The field keeps the shape the window starts with. Later sizes crop it.
    const aspect = Math.max(.5, Math.min(2.5, canvas.width / canvas.height));
    const snap = (v: number) => Math.round(v / 8) * 8;
    const area = myceliumPreview ? 200000 : 1600000;
    const field: MGFX.Size = { width: snap(Math.sqrt(area * aspect)), height: snap(Math.sqrt(area / aspect)) };
    const cells = field.width * field.height;

    const buffer = (label: string, size: number, usage = GPUBufferUsage.STORAGE) =>
        must(device.createBuffer({ label, size, usage: usage | GPUBufferUsage.COPY_DST }), `the ${label} buffer`);
    const uniformData = new Float32Array(72);
    const uniforms = buffer("uniforms", uniformData.byteLength, GPUBufferUsage.UNIFORM);
    const agents = buffer("agents", agentCount * 16);
    const deposits = buffer("deposits", cells * 12);
    const trails = [buffer("trail 0", cells * 16), buffer("trail 1", cells * 16)] as const;
    const food = buffer("food", cells * 4);
    const segments = buffer("segments", maxSegments * 16);
    const bloomBytes = cells / bloomScale ** 2 * 16;
    const bloom = buffer("bloom", bloomBytes), bloomTemp = buffer("bloom temp", bloomBytes);

    type Access = "uniform" | "storage" | "read-only-storage";
    const layout = (visibility: number, types: Access[]) => device.createBindGroupLayout({
        entries: types.map((type, binding) => ({ binding, visibility, buffer: { type } })),
    });
    const group = (bindLayout: GPUBindGroupLayout, buffers: GPUBuffer[]) => device.createBindGroup({
        layout: bindLayout, entries: buffers.map((b, binding) => ({ binding, resource: { buffer: b } })),
    });

    const computeLayout = layout(GPUShaderStage.COMPUTE, ["uniform", "storage", "storage", "read-only-storage",
        "storage", "storage", "read-only-storage", "storage", "storage"]);
    const computeModule = device.createShaderModule({ label: "simulation", code: simulation });
    const kernel = (entryPoint: string) => device.createComputePipeline({
        label: entryPoint,
        layout: device.createPipelineLayout({ bindGroupLayouts: [computeLayout] }),
        compute: { module: computeModule, entryPoint },
    });
    const kernels = {
        seed: kernel("seed"), wander: kernel("wander"), spread: kernel("spread"), inscribe: kernel("inscribe"),
        shrink: kernel("shrink"), blurX: kernel("blurX"), blurY: kernel("blurY"),
    };
    const computeGroups = [0, 1].map(i => group(computeLayout,
        [uniforms, agents, deposits, trails[i]!, trails[1 - i]!, food, segments, bloom, bloomTemp]));

    const displayLayout = layout(GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT,
        ["uniform", "read-only-storage", "read-only-storage"]);
    const displayModule = device.createShaderModule({ label: "display", code: display });
    const displayPipeline = device.createRenderPipeline({
        layout: device.createPipelineLayout({ bindGroupLayouts: [displayLayout] }),
        vertex: { module: displayModule, entryPoint: "vertex" },
        fragment: { module: displayModule, entryPoint: "fragment", targets: [{ format }] },
        primitive: { topology: "triangle-list" },
    });
    const displayGroups = trails.map(trail => group(displayLayout, [uniforms, trail, bloom]));

    const score = new Score();

    const pulses = Array.from({ length: pulseCount }, () => ({ x: 0, y: 0, start: -100, strength: 0 }));
    let strikes: Strike[] = [];
    let nextPulse = 0;
    let time = 0, pending = 0, frame = 0, current = 0;
    let last: number | undefined;
    let sceneIndex = 0, sceneStart = 0;
    let shownWord = "", foodGain = 0;
    let strokeCount = 0, strokeRadius = 0;


    // What is on screen. It eases towards the scene, so scenes melt together.
    const live: { behaviour: Behaviour; palette: [RGB, RGB, RGB]; background: RGB } = {
        behaviour: { ...scenes[0]!.behaviour },
        palette: [...scenes[0]!.palette],
        background: scenes[0]!.background,
    };

    const choose = (index: number) => { sceneIndex = index; sceneStart = time; };
    const view = (): [number, number] => {
        const ratio = (canvas.width / canvas.height) / (field.width / field.height);
        return ratio > 1 ? [1, 1 / ratio] : [ratio, 1];
    };
    const pulse = (x: number, y: number, strength: number) => {
        pulses[nextPulse++ % pulseCount] = { x, y, start: time, strength };
    };

    function ease(dt: number) {
        const scene = scenes[sceneIndex]!;
        const t = 1 - Math.exp(-dt * 1.1);
        for (const key of Object.keys(live.behaviour) as (keyof Behaviour)[]) {
            live.behaviour[key] = mix(live.behaviour[key], scene.behaviour[key], t);
        }
        live.palette = [0, 1, 2].map(i => mixRGB(live.palette[i]!, scene.palette[i]!, t)) as [RGB, RGB, RGB];
        live.background = mixRGB(live.background, scene.background, t);
        foodGain = mix(foodGain, scene.word ? 5 : 0, 1 - Math.exp(-dt * 1.6));
    }

    function writeUniforms() {
        const b = live.behaviour;
        uniformData.set([
            field.width, field.height, time, frame,
            ...view(), glow.value, foodGain,
            0, 0, 0, 0,
            b.sensorAngle, b.sensorDistance, b.turn, b.speed,
            b.decay, b.diffuse, b.next, b.previous,
            ...live.palette.flatMap(c => [...c, 1]),
            ...live.background, 1,
            ...pulses.flatMap(p => [p.x, p.y, time - p.start, time - p.start < 4 ? p.strength : 0]),
            strokeCount, strokeRadius, 0, 0,
        ]);
        device.queue.writeBuffer(uniforms, 0, uniformData);
    }

    function compute(...passes: [pipeline: GPUComputePipeline, x: number, y?: number][]) {
        const encoder = device.createCommandEncoder();
        const pass = encoder.beginComputePass();
        pass.setBindGroup(0, computeGroups[current]!);
        for (const [pipeline, x, y] of passes) {
            pass.setPipeline(pipeline);
            pass.dispatchWorkgroups(x, y ?? 1);
        }
        pass.end();
        device.queue.submit([encoder.finish()]);
    }
    const tiles = (size: number) => Math.ceil(size / 8);

    function updateWord() {
        const word = scenes[sceneIndex]!.word || "";
        // With no word the old one stays in the food map while its pull fades.
        if (!word || word === shownWord) return;
        shownWord = word;
        const strokes = layoutWord(word, field);
        strokeCount = strokes.length / 4;
        strokeRadius = Math.max(3, Math.min(13, 60 / word.length));
        device.queue.writeBuffer(segments, 0, strokes);
        writeUniforms();
        compute([kernels.inscribe, tiles(field.width), tiles(field.height)]);
    }

    function simulate() {
        const dt = 1 / stepsPerSecond;
        time += dt;
        frame++;
        if (time - sceneStart > sceneSeconds) choose((sceneIndex + 1) % scenes.length);
        ease(dt);
        strikes.push(...score.advance(time, scenes[sceneIndex]!, volume.value));
        for (const s of strikes.filter(s => s.time <= time)) {
            pulse((.5 + s.pan * .42) * field.width, (.12 + s.height * .76) * field.height, s.strength * shock.value);
        }
        strikes = strikes.filter(s => s.time > time);
        updateWord();
        writeUniforms();
        compute([kernels.wander, agentCount / 256], [kernels.spread, tiles(field.width), tiles(field.height)]);
        current = 1 - current;
    }

    function draw(now: number) {
        const elapsed = last === undefined || offline.value >= .5 ? 1 / stepsPerSecond : Math.max(0, (now - last) / 1000);
        last = now;
        // Fixed steps keep the motion the same at any refresh rate.
        pending = Math.min(3, pending + elapsed * stepsPerSecond * speed.value);
        for (; pending > .999; pending--) simulate();

        writeUniforms();
        const width = tiles(field.width / bloomScale), height = tiles(field.height / bloomScale);
        compute([kernels.shrink, width, height], [kernels.blurX, width, height], [kernels.blurY, width, height]);

        const encoder = device.createCommandEncoder();
        const pass = encoder.beginRenderPass({ colorAttachments: [{
            view: surface.getCurrentTexture().createView(),
            clearValue: { r: 0, g: 0, b: 0, a: 1 }, loadOp: "clear", storeOp: "store",
        }] });
        pass.setPipeline(displayPipeline);
        pass.setBindGroup(0, displayGroups[current]!);
        pass.draw(3);
        pass.end();
        device.queue.submit([encoder.finish()]);
        return frame;
    }

    writeUniforms();
    compute([kernels.seed, agentCount / 256]);
    console.log(`Mycelium: ${agentCount.toLocaleString()} agents on a ${field.width} x ${field.height} field`);
    // macOS may keep the 1.0 executable mapped after replacing the bundle.
    // 1.1+ calls myceliumDraw before servicing RAF. Yield to it permanently
    // on the first direct call so there is only one simulation clock.
    let nativeClock = false;
    Object.assign(globalThis, {myceliumDraw(now: number) {
        nativeClock = true;
        return draw(now);
    }});
    function legacyFrame(now: number) {
        if (nativeClock) return;
        draw(now);
        requestAnimationFrame(legacyFrame);
    }
    requestAnimationFrame(legacyFrame);
}

if (navigator.gpu) {
    main().catch(error => {
        console.error("Mycelium GPU initialization failed", String(error));
        Object.assign(globalThis, {myceliumGPUFailed: true});
    });
} else {
    startCPU(canvas.width, canvas.height, sceneSeconds);
}
