const device = await (await navigator.gpu.requestAdapter()).requestDevice();
function check(ok, message) {
    if (!ok) throw Error(message);
}

let invalid;
try { device.pushErrorScope("bogus"); } catch (e) { invalid = e; }
check(invalid instanceof TypeError, "bad filter");
const empty = device.popErrorScope();
check(empty instanceof Promise, "pop must return a promise");
const underflow = await empty.catch(e => e);
check(underflow.name === "OperationError", "empty stack");

// An unmatched inner filter must let validation errors reach the outer scope.
device.pushErrorScope("validation");
device.pushErrorScope("out-of-memory");
device.createShaderModule({code: "not valid WGSL"});
const inner = device.popErrorScope();
const outer = device.popErrorScope();
check(await inner === null, "wrong filter captured validation");
const error = await outer;
check(error instanceof GPUError && error instanceof GPUValidationError && error.message.length > 0,
    "missing validation error");

// Pop before awaiting and consume the two pipeline results in reverse order.
device.pushErrorScope("internal");
device.pushErrorScope("validation");
const shader = device.createShaderModule({code: "@compute @workgroup_size(1) fn main() {}"});
device.createComputePipeline({ layout: "auto", compute: { module: shader, entryPoint: "missing" } });
const badPipeline = device.popErrorScope();
device.pushErrorScope("validation");
device.createComputePipeline({ layout: "auto", compute: { module: shader, entryPoint: "main" } });
const goodPipeline = device.popErrorScope();
check(await goodPipeline === null, "valid pipeline");
check((await badPipeline) instanceof GPUValidationError, "invalid pipeline");
check(await device.popErrorScope() === null, "internal scope");
console.log("WebGPU error scopes passed");
