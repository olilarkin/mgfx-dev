#include "triangle_demo.h"
#include <cstring>

namespace {

WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

const char* triangleShaderSource = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 3>(
        vec2f( 0.0,  0.5),   // top
        vec2f(-0.5, -0.5),   // bottom left
        vec2f( 0.5, -0.5)    // bottom right
    );

    var colors = array<vec3f, 3>(
        vec3f(1.0, 0.0, 0.0),  // red
        vec3f(0.0, 1.0, 0.0),  // green
        vec3f(0.0, 0.0, 1.0)   // blue
    );

    var output: VertexOutput;
    output.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    output.color = colors[vertexIndex];
    return output;
}

@fragment
fn fs_main(@location(0) color: vec3f) -> @location(0) vec4f {
    return vec4f(color, 1.0);
}
)";

} // anonymous namespace

TriangleDemo::TriangleDemo(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
    createPipeline();
}

TriangleDemo::~TriangleDemo() {
    if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
    if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
}

void TriangleDemo::onRender(WGPURenderPassEncoder encoder) {
    wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
    wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
}

void TriangleDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;
        default:
            break;
    }
}

void TriangleDemo::createPipeline() {
    WGPUDevice device = ctx_.device();

    // Create shader module
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(triangleShaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Triangle Shader");
    shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    // Create render pipeline
    WGPUColorTargetState colorTarget = {};
    colorTarget.format = window_->surfaceFormat();
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = shaderModule_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Triangle Pipeline");
    pipelineDesc.vertex.module = shaderModule_;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_None;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;

    pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
}
