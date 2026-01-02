#define SDL_MAIN_HANDLED
#include "sdl3webgpu.h"
#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

struct Uniforms {
    float angle;
    float scale;
    float offsetX;
    float offsetY;
};

const char* shaderSource = R"(
struct Uniforms {
    angle: f32,
    scale: f32,
    offset: vec2f,
}
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 3>(
        vec2f( 0.0,  0.5),
        vec2f(-0.5, -0.5),
        vec2f( 0.5, -0.5)
    );
    let p = pos[vertexIndex];
    let c = cos(uniforms.angle);
    let s = sin(uniforms.angle);
    let rotated = vec2f(p.x * c - p.y * s, p.x * s + p.y * c);
    return vec4f(rotated * uniforms.scale + uniforms.offset, 0.0, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return vec4f(1.0, 0.3, 0.0, 1.0);  // Orange
}
)";

static WGPUAdapter requestedAdapter = NULL;
static WGPUDevice requestedDevice = NULL;

static void onAdapterRequestEnded(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void* userdata1, void* userdata2) {
    (void)userdata1;
    (void)userdata2;
    if (status == WGPURequestAdapterStatus_Success) {
        requestedAdapter = adapter;
    } else {
        fprintf(stderr, "Could not get WebGPU adapter: %.*s\n", (int)message.length, message.data);
    }
}

static void onDeviceRequestEnded(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message, void* userdata1, void* userdata2) {
    (void)userdata1;
    (void)userdata2;
    if (status == WGPURequestDeviceStatus_Success) {
        requestedDevice = device;
    } else {
        fprintf(stderr, "Could not get WebGPU device: %.*s\n", (int)message.length, message.data);
    }
}

static void onDeviceError(WGPUDevice const* device, WGPUErrorType type, WGPUStringView message, void* userdata1, void* userdata2) {
    (void)device;
    (void)userdata1;
    (void)userdata2;
    fprintf(stderr, "WebGPU device error (%d): %.*s\n", type, (int)message.length, message.data);
}

WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    // Init SDL
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window *window = SDL_CreateWindow("WebGPU Triangle", 640, 480, SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE);

    // Init WebGPU
    WGPUInstance instance = wgpuCreateInstance(NULL);
    if (!instance) {
        fprintf(stderr, "Could not create WebGPU instance\n");
        return 1;
    }

    // Get surface
    WGPUSurface surface = SDL_GetWGPUSurface(instance, window);

    // Request adapter
    WGPURequestAdapterOptions adapterOpts = {};
    adapterOpts.compatibleSurface = surface;

    WGPURequestAdapterCallbackInfo adapterCallbackInfo = {};
    adapterCallbackInfo.callback = onAdapterRequestEnded;
    wgpuInstanceRequestAdapter(instance, &adapterOpts, adapterCallbackInfo);
    while (!requestedAdapter) {
        wgpuInstanceProcessEvents(instance);
    }
    WGPUAdapter adapter = requestedAdapter;

    // Request device
    WGPUDeviceDescriptor deviceDesc = {};
    deviceDesc.label = toStringView("My Device");
    deviceDesc.defaultQueue.label = toStringView("Default Queue");

    WGPUUncapturedErrorCallbackInfo errorCallbackInfo = {};
    errorCallbackInfo.callback = onDeviceError;
    deviceDesc.uncapturedErrorCallbackInfo = errorCallbackInfo;

    WGPURequestDeviceCallbackInfo deviceCallbackInfo = {};
    deviceCallbackInfo.callback = onDeviceRequestEnded;
    wgpuAdapterRequestDevice(adapter, &deviceDesc, deviceCallbackInfo);
    while (!requestedDevice) {
        wgpuInstanceProcessEvents(instance);
    }
    WGPUDevice device = requestedDevice;

    WGPUQueue queue = wgpuDeviceGetQueue(device);

    // Configure surface
    WGPUSurfaceCapabilities caps = {};
    wgpuSurfaceGetCapabilities(surface, adapter, &caps);

    WGPUTextureFormat surfaceFormat = caps.formats[0];

    int width, height;
    SDL_GetWindowSizeInPixels(window, &width, &height);

    int windowWidth, windowHeight;
    SDL_GetWindowSize(window, &windowWidth, &windowHeight);

    WGPUSurfaceConfiguration config = {};
    config.device = device;
    config.format = surfaceFormat;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = width;
    config.height = height;
    config.presentMode = WGPUPresentMode_Fifo;
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    wgpuSurfaceConfigure(surface, &config);

    // Create shader module
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(shaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Triangle Shader");
    WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    // Create uniform buffer for rotation angle and position
    WGPUBufferDescriptor bufferDesc = {};
    bufferDesc.label = toStringView("Uniforms");
    bufferDesc.size = sizeof(Uniforms);
    bufferDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    WGPUBuffer uniformBuffer = wgpuDeviceCreateBuffer(device, &bufferDesc);

    // Create bind group layout
    WGPUBindGroupLayoutEntry bindGroupLayoutEntry = {};
    bindGroupLayoutEntry.binding = 0;
    bindGroupLayoutEntry.visibility = WGPUShaderStage_Vertex;
    bindGroupLayoutEntry.buffer.type = WGPUBufferBindingType_Uniform;
    bindGroupLayoutEntry.buffer.minBindingSize = sizeof(Uniforms);

    WGPUBindGroupLayoutDescriptor bindGroupLayoutDesc = {};
    bindGroupLayoutDesc.label = toStringView("Bind Group Layout");
    bindGroupLayoutDesc.entryCount = 1;
    bindGroupLayoutDesc.entries = &bindGroupLayoutEntry;
    WGPUBindGroupLayout bindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &bindGroupLayoutDesc);

    // Create bind group
    WGPUBindGroupEntry bindGroupEntry = {};
    bindGroupEntry.binding = 0;
    bindGroupEntry.buffer = uniformBuffer;
    bindGroupEntry.offset = 0;
    bindGroupEntry.size = sizeof(Uniforms);

    WGPUBindGroupDescriptor bindGroupDesc = {};
    bindGroupDesc.label = toStringView("Bind Group");
    bindGroupDesc.layout = bindGroupLayout;
    bindGroupDesc.entryCount = 1;
    bindGroupDesc.entries = &bindGroupEntry;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

    // Create pipeline layout
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
    pipelineLayoutDesc.label = toStringView("Pipeline Layout");
    pipelineLayoutDesc.bindGroupLayoutCount = 1;
    pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

    // Create render pipeline
    WGPUColorTargetState colorTarget = {};
    colorTarget.format = surfaceFormat;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = shaderModule;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Triangle Pipeline");
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = shaderModule;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_None;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;

    WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

    // Main loop
    SDL_Event event;
    int running = 1;
    Uint64 startTime = SDL_GetTicks();

    // Mouse state
    bool dragging = false;
    float lastMouseX = 0, lastMouseY = 0;
    float offsetX = 0, offsetY = 0;
    float scale = 1.0f;

    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = 0;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
                dragging = true;
                lastMouseX = event.button.x;
                lastMouseY = event.button.y;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT) {
                dragging = false;
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && dragging) {
                float dx = event.motion.x - lastMouseX;
                float dy = event.motion.y - lastMouseY;
                // Convert to normalized device coordinates (-1 to 1)
                offsetX += dx / (windowWidth / 2.0f);
                offsetY -= dy / (windowHeight / 2.0f);  // Y is inverted
                lastMouseX = event.motion.x;
                lastMouseY = event.motion.y;
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                scale *= (1.0f + event.wheel.y * 0.1f);
                if (scale < 0.1f) scale = 0.1f;
                if (scale > 10.0f) scale = 10.0f;
            } else if (event.type == SDL_EVENT_WINDOW_RESIZED) {
                SDL_GetWindowSizeInPixels(window, &width, &height);
                SDL_GetWindowSize(window, &windowWidth, &windowHeight);
                config.width = width;
                config.height = height;
                wgpuSurfaceConfigure(surface, &config);
            }
        }

        // Update uniforms
        float time = (SDL_GetTicks() - startTime) / 1000.0f;
        Uniforms uniforms = {};
        uniforms.angle = time;
        uniforms.scale = scale;
        uniforms.offsetX = offsetX;
        uniforms.offsetY = offsetY;
        wgpuQueueWriteBuffer(queue, uniformBuffer, 0, &uniforms, sizeof(Uniforms));

        // Get current texture
        WGPUSurfaceTexture surfaceTexture;
        wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);
        if (surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
            surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
            continue;
        }

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = surfaceFormat;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        WGPUTextureView targetView = wgpuTextureCreateView(surfaceTexture.texture, &viewDesc);

        // Create command encoder
        WGPUCommandEncoderDescriptor encoderDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &encoderDesc);

        // Begin render pass
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = targetView;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.05, 0.05, 0.05, 1.0};

        WGPURenderPassDescriptor renderPassDesc = {};
        renderPassDesc.colorAttachmentCount = 1;
        renderPassDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder renderPass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);
        wgpuRenderPassEncoderSetPipeline(renderPass, pipeline);
        wgpuRenderPassEncoderSetBindGroup(renderPass, 0, bindGroup, 0, NULL);
        wgpuRenderPassEncoderDraw(renderPass, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(renderPass);
        wgpuRenderPassEncoderRelease(renderPass);

        // Submit
        WGPUCommandBufferDescriptor cmdBufferDesc = {};
        WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufferDesc);
        wgpuQueueSubmit(queue, 1, &cmdBuffer);

        // Present
        wgpuSurfacePresent(surface);

        // Cleanup frame resources
        wgpuCommandBufferRelease(cmdBuffer);
        wgpuCommandEncoderRelease(encoder);
        wgpuTextureViewRelease(targetView);
        wgpuTextureRelease(surfaceTexture.texture);
    }

    // Cleanup
    wgpuRenderPipelineRelease(pipeline);
    wgpuPipelineLayoutRelease(pipelineLayout);
    wgpuBindGroupRelease(bindGroup);
    wgpuBindGroupLayoutRelease(bindGroupLayout);
    wgpuBufferRelease(uniformBuffer);
    wgpuShaderModuleRelease(shaderModule);
    wgpuQueueRelease(queue);
    wgpuDeviceRelease(device);
    wgpuAdapterRelease(adapter);
    wgpuSurfaceRelease(surface);
    wgpuInstanceRelease(instance);

    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
