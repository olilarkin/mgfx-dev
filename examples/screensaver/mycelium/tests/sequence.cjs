// Exercise the packaged scheduler and command graph, without emulating WGSL.
const assert = require("node:assert/strict");
const vm = require("node:vm");
const code = require("node:fs").readFileSync(__dirname+"/../dist/Mycelium.saver/Contents/Resources/sketch/main.js","utf8");
async function run(preview,legacy=false) {
    let callbacks=[];
    const counts={}, sizes={}, values=[];
    let pipeline;
    const pass={setBindGroup(){},setPipeline(p){pipeline=p},end(){},
        dispatchWorkgroups(x,y){
            if (pipeline==="seed" || pipeline==="wander") assert.equal(x*256,preview?262144:2097152);
            counts[pipeline]=(counts[pipeline]||0)+1;
        }, draw(n){assert.equal(n,3); counts.draw=(counts.draw||0)+1;}};
    const device = {
        createBuffer(b){sizes[b.label]=b.size;return b;},
        createBindGroupLayout:b=>b,createBindGroup:b=>b,createShaderModule:b=>b,
        createComputePipeline:b=>b.compute.entryPoint,createPipelineLayout:b=>b,
        createRenderPipeline:b=>b,createCommandEncoder:()=>({
            beginComputePass:()=>pass,beginRenderPass:()=>pass,finish:()=>({})
        }), queue:{submit(){},writeBuffer(b,o,data){
            if(b.label==="uniforms") {
                assert(data.every(Number.isFinite));
                if(data[3]%1080===1000) values.push(data[20].toFixed(2)+","+data[21].toFixed(2));
            }
        }}
    };
    const surface={configure(){},getCurrentTexture:()=>({createView(){}})};
    const scope={
        console,myceliumPreview:preview,
        requestAnimationFrame(cb){callbacks.push(cb);},
        canvas:{width:1280,height:800,getContext:()=>surface},
        mgfx:{param:(k,v)=>({value:v.default}),params:{}},
        GPUBufferUsage:{STORAGE:1,COPY_DST:2,UNIFORM:4},GPUShaderStage:{COMPUTE:1,VERTEX:2,FRAGMENT:4},
        navigator:{gpu:{requestAdapter:()=>({requestDevice:()=>device}),getPreferredCanvasFormat:()=>"bgra8unorm"}}
    };
    vm.runInNewContext(code,scope);
    await new Promise(resolve=>setImmediate(resolve));
    for(let i=0;i<5460;i++){
        const ms=i*1000/60;
        if(!legacy) assert.equal(scope.myceliumDraw(ms),i+1);
        for(const cb of callbacks.splice(0)) cb(ms);
        assert.equal(callbacks.length,legacy ? 1 : 0);
    }
    assert.equal(counts.draw,5460);
    assert.equal(counts.inscribe,1);
    assert.equal(counts.seed,1);
    assert.equal(counts.wander,counts.spread);
    assert.equal(new Set(values).size,5);
    // Skip several seconds of host callbacks and resume without a backlog.
    assert.equal(scope.myceliumDraw(98000),5463);
    assert.equal(scope.myceliumDraw(98017),5464);
    console.log("PASS",counts);
}
run(false).then(()=>run(true)).then(()=>run(false,true)).catch(e=>{ console.error(e);process.exitCode=1; });
