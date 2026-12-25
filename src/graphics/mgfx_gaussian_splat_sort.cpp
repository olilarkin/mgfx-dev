#include "mgfx_gaussian_splat_sort.h"

#include <algorithm>
#include <cstring>

namespace mgfx::detail {
namespace {

// Four stable 8-bit passes, like Gaussian Splat Lite's WebGPU radix sort.
// One workgroup handles four consecutive stripes of 256 splats. No subgroup
// operations or cross-workgroup spin waits are needed.
constexpr uint32_t blockSize = 1024;
constexpr char shader[] = R"wgsl(
@group(0) @binding(0) var<storage, read_write> src: array<vec2u>;
@group(0) @binding(1) var<storage, read_write> dst: array<vec2u>;
@group(0) @binding(2) var<storage, read_write> counts: array<u32>;
@group(0) @binding(3) var<storage, read_write> order: array<u32>;
// Instance is 48 bytes. Its first three floats hold the model-space center.
@group(0) @binding(4) var<storage, read> instances: array<vec4f>;
@group(0) @binding(5) var<uniform> direction: vec3f;
@group(0) @binding(6) var<uniform> shift: u32;

const lanes = 256u;
const block = 1024u;
fn digit(key: u32) -> u32 { return (key >> shift) & 255u; }
var<workgroup> histogram: array<atomic<u32>, 256>;

@compute @workgroup_size(256)
fn tally(@builtin(local_invocation_index) lane: u32,
         @builtin(workgroup_id) id: vec3u, @builtin(num_workgroups) grid: vec3u) {
    for (var k = 0u; k < block; k += lanes) {
        let i = id.x * block + k + lane;
        if (i < arrayLength(&order)) {
            var key: u32;
            if (shift == 0u) {
                let depth = dot(instances[3u * i].xyz, direction);
                // Canonicalize signed zero in integer space. Backend fast-math
                // can otherwise optimize away a floating-point zero selection.
                let raw = bitcast<u32>(depth);
                let bits = select(raw, 0u, (raw & 0x7fffffffu) == 0u);
                key = select(bits ^ 0x7fffffffu, bits, (bits >> 31u) != 0u);
                src[i] = vec2u(key, i);
            } else {
                key = src[i].x;
            }
            atomicAdd(&histogram[digit(key)], 1u);
        }
    }
    workgroupBarrier();
    counts[lane * grid.x + id.x] = atomicLoad(&histogram[lane]);
}

// Inclusive scan within a workgroup. Each step reads the previous step's
// values before any lane overwrites them.
var<workgroup> scan: array<u32, 256>;
fn inclusive(lane: u32, value: u32) -> u32 {
    var sum = value;
    for (var step = 1u; step < lanes; step *= 2u) {
        scan[lane] = sum;
        workgroupBarrier();
        if (lane >= step) { sum += scan[lane - step]; }
        workgroupBarrier();
    }
    return sum;
}

// One group per digit. The final 256 entries hold the digit totals.
@compute @workgroup_size(256)
fn prefix(@builtin(local_invocation_index) lane: u32, @builtin(workgroup_id) id: vec3u) {
    let n = arrayLength(&counts) / lanes - 1u;
    let chunk = (n + lanes - 1u) / lanes;
    let first = id.x * n + lane * chunk;
    let end = min(first + chunk, (id.x + 1u) * n);
    var total = 0u;
    for (var i = first; i < end; i++) { total += counts[i]; }
    let sum = inclusive(lane, total);
    var offset = sum - total;
    for (var i = first; i < end; i++) {
        let count = counts[i];
        counts[i] = offset;
        offset += count;
    }
    if (lane == lanes - 1u) { counts[n * lanes + id.x] = sum; }
}

@compute @workgroup_size(256)
fn bases(@builtin(local_invocation_index) lane: u32) {
    let i = arrayLength(&counts) - lanes + lane;
    let total = counts[i];
    counts[i] = inclusive(lane, total) - total;
}

var<workgroup> offsets: array<u32, 256>;
var<workgroup> votes: array<atomic<u32>, 2048>;

@compute @workgroup_size(256)
fn scatter(@builtin(local_invocation_index) lane: u32,
           @builtin(workgroup_id) id: vec3u, @builtin(num_workgroups) grid: vec3u) {
    offsets[lane] = counts[lanes * grid.x + lane] + counts[lane * grid.x + id.x];
    let word = lane / 32u;
    let bit = 1u << (lane % 32u);
    for (var k = 0u; k < block; k += lanes) {
        let i = id.x * block + k + lane;
        let valid = i < arrayLength(&order);
        var pair: vec2u;
        var bucket: u32;
        if (valid) {
            pair = src[i];
            bucket = digit(pair.x);
            atomicOr(&votes[word * lanes + bucket], bit);
        }
        workgroupBarrier();

        // Counting only earlier lanes gives a stable rank independent of
        // scheduling. An atomic increment here would scramble equal digits.
        if (valid) {
            var pos = offsets[bucket];
            for (var w = 0u; w < word; w++) {
                pos += countOneBits(atomicLoad(&votes[w * lanes + bucket]));
            }
            pos += countOneBits(atomicLoad(&votes[word * lanes + bucket]) & (bit - 1u));
            if (shift == 24u) { order[pos] = pair.y; }
            else { dst[pos] = pair; }
        }
        if (k + lanes < block) {
            workgroupBarrier();
            var size = 0u;
            for (var w = 0u; w < 8u; w++) {
                size += countOneBits(atomicExchange(&votes[w * lanes + lane], 0u));
            }
            offsets[lane] += size;
            workgroupBarrier();
        }
    }
}
)wgsl";

} // namespace

SplatGpuSort::~SplatGpuSort() {
    for (auto group : groups_) if (group) wgpuBindGroupRelease(group);
    for (auto stage : stages_) if (stage) wgpuComputePipelineRelease(stage);
    for (auto buffer : {pairs_[0], pairs_[1], counts_, direction_, shifts_}) {
        if (buffer) wgpuBufferRelease(buffer);
    }
}

bool SplatGpuSort::init(WGPUDevice device, WGPUQueue queue, WGPUBuffer instances,
                        WGPUBuffer indices, uint32_t count, const WGPULimits& limits) {
    device_ = device;
    blocks_ = (count - 1) / blockSize + 1;
    if (blocks_ > limits.maxComputeWorkgroupsPerDimension ||
        limits.maxComputeWorkgroupsPerDimension < 256 ||
        limits.maxComputeInvocationsPerWorkgroup < 256 || limits.maxComputeWorkgroupSizeX < 256 ||
        limits.maxComputeWorkgroupStorageSize < 9216 || limits.maxStorageBuffersPerShaderStage < 5)
        return false;

    auto makeBuffer = [device](uint64_t size, WGPUBufferUsage usage) {
        WGPUBufferDescriptor desc{};
        desc.size = size;
        desc.usage = usage;
        return wgpuDeviceCreateBuffer(device, &desc);
    };
    for (auto& pair : pairs_) {
        pair = makeBuffer(8ull * count, WGPUBufferUsage_Storage);
        if (!pair) return false;
    }
    counts_ = makeBuffer(256ull * (blocks_ + 1) * sizeof(uint32_t), WGPUBufferUsage_Storage);
    const auto uniform = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    const auto stride = std::max(16u, limits.minUniformBufferOffsetAlignment);
    direction_ = makeBuffer(16, uniform);
    shifts_ = makeBuffer(4 * stride, uniform);
    if (!counts_ || !direction_ || !shifts_) return false;

    WGPUBindGroupLayoutEntry bindings[7]{};
    for (uint32_t i = 0; i < 7; ++i) {
        bindings[i].binding = i;
        bindings[i].visibility = WGPUShaderStage_Compute;
        bindings[i].buffer.type = i < 4 ? WGPUBufferBindingType_Storage :
                                  i == 4 ? WGPUBufferBindingType_ReadOnlyStorage :
                                           WGPUBufferBindingType_Uniform;
    }
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 7;
    layoutDesc.entries = bindings;
    auto layout = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);
    if (!layout) return false;

    for (uint32_t i = 0; i < 4; ++i) {
        uint32_t shift = i * 8;
        wgpuQueueWriteBuffer(queue, shifts_, i * stride, &shift, sizeof(shift));
        WGPUBuffer buffers[] = {pairs_[i % 2], pairs_[1 - i % 2], counts_, indices,
                                instances, direction_, shifts_};
        WGPUBindGroupEntry entries[7]{};
        for (uint32_t j = 0; j < 7; ++j) {
            entries[j].binding = j;
            entries[j].buffer = buffers[j];
            entries[j].size = wgpuBufferGetSize(buffers[j]);
        }
        entries[6].offset = i * stride;
        entries[6].size = sizeof(shift);
        WGPUBindGroupDescriptor group{};
        group.layout = layout;
        group.entryCount = 7;
        group.entries = entries;
        groups_[i] = wgpuDeviceCreateBindGroup(device, &group);
    }

    WGPUPipelineLayoutDescriptor desc{};
    desc.bindGroupLayoutCount = 1;
    desc.bindGroupLayouts = &layout;
    auto pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &desc);
    wgpuBindGroupLayoutRelease(layout);
    if (!pipelineLayout) return false;
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = {shader, sizeof(shader) - 1};
    WGPUShaderModuleDescriptor moduleDesc{};
    moduleDesc.nextInChain = &source.chain;
    auto module = wgpuDeviceCreateShaderModule(device, &moduleDesc);
    if (module) {
        const char* names[] = {"tally", "prefix", "bases", "scatter"};
        for (int i = 0; i < 4; ++i) {
            WGPUComputePipelineDescriptor pipeline{};
            pipeline.layout = pipelineLayout;
            pipeline.compute.module = module;
            pipeline.compute.entryPoint = {names[i], std::strlen(names[i])};
            stages_[i] = wgpuDeviceCreateComputePipeline(device, &pipeline);
        }
        wgpuShaderModuleRelease(module);
    }
    wgpuPipelineLayoutRelease(pipelineLayout);
    for (int i = 0; i < 4; ++i) if (!groups_[i] || !stages_[i]) return false;
    return true;
}

bool SplatGpuSort::submit(WGPUQueue queue, const std::array<float, 3>& direction) {
    wgpuQueueWriteBuffer(queue, direction_, 0, direction.data(), sizeof(direction));
    // The caller can already be recording a render pass. Queue this independent
    // command buffer before the caller submits that pass, without a CPU wait.
    auto encoder = wgpuDeviceCreateCommandEncoder(device_, nullptr);
    if (!encoder) return false;
    auto pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
    if (!pass) {
        wgpuCommandEncoderRelease(encoder);
        return false;
    }
    const uint32_t dispatch[] = {blocks_, 256, 1, blocks_};
    for (auto group : groups_) {
        wgpuComputePassEncoderSetBindGroup(pass, 0, group, 0, nullptr);
        for (int i = 0; i < 4; ++i) {
            wgpuComputePassEncoderSetPipeline(pass, stages_[i]);
            wgpuComputePassEncoderDispatchWorkgroups(pass, dispatch[i], 1, 1);
        }
    }
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
    auto commands = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);
    if (!commands) return false;
    wgpuQueueSubmit(queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    return true;
}

} // namespace mgfx::detail
