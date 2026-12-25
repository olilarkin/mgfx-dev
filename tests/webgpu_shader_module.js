const device = await (await navigator.gpu.requestAdapter()).requestDevice();
function check(ok, message) {
    if (!ok) throw Error(message);
}

// A fragment stage can write depth without any color outputs.
device.pushErrorScope("validation");
const shader = device.createShaderModule({code: `
    @vertex fn vs() -> @builtin(position) vec4f { return vec4f(0, 0, 0, 1); }
    @fragment fn fs() -> @builtin(frag_depth) f32 { return 0.5; }
`});
const format = "depth24plus";
const depth = device.createTexture({
    size: [4, 4], format, usage: GPUTextureUsage.RENDER_ATTACHMENT
});
const pipeline = device.createRenderPipeline({
    layout: "auto",
    vertex: {module: shader, entryPoint: "vs"},
    fragment: {module: shader, entryPoint: "fs", targets: []},
    depthStencil: {format, depthWriteEnabled: true, depthCompare: "always"}
});
const encoder = device.createCommandEncoder();
const pass = encoder.beginRenderPass({
    colorAttachments: [],
    depthStencilAttachment: {
        view: depth.createView(), depthClearValue: 1, depthLoadOp: "clear", depthStoreOp: "store"
    }
});
pass.setPipeline(pipeline);
pass.draw(3);
pass.end();
device.queue.submit([encoder.finish()]);
const error = await device.popErrorScope();
check(error === null, error?.message);

device.pushErrorScope("validation");
const code = "// 😀\nfn f() { /* π */ let x = missing; }";
const invalid = device.createShaderModule({code});
const validation = device.popErrorScope();
const first = invalid.getCompilationInfo();
check(first instanceof Promise, "expected a compilation info promise");
const [info, clean, again] = await Promise.all([first, shader.getCompilationInfo(), invalid.getCompilationInfo()]);
check((await validation) instanceof GPUValidationError, "missing shader validation error");
check(clean.messages.length === 0, "unexpected shader diagnostics");
const empty = await device.createShaderModule({code: ""}).getCompilationInfo();
check(empty.messages.length === 0, "empty WGSL module");
const msg = info.messages.find(m => m.type === "error" && m.message.includes("missing"));
check(msg && msg.lineNum === 2, "expected a diagnostic on line 2");
check(Object.isFrozen(info.messages) && Object.isFrozen(msg), "mutable shader diagnostics");
check(msg.offset === code.indexOf("missing") && msg.linePos === msg.offset - code.indexOf("\n")
    && msg.length === "missing".length, "expected UTF-16 diagnostic positions " + JSON.stringify(msg));
check(JSON.stringify(info) === JSON.stringify(again), "inconsistent shader diagnostics");
console.log("WebGPU shader module tests passed");
