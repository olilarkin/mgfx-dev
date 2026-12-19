#include "mgfx_graphite.h"
#include "mgfx_knob_design.h"

#include "include/core/SkSurface.h"

#include <cstdio>
#include <dawn/dawn_proc.h>
#include <dawn/native/DawnNative.h>

// Dawn's null backend runs Graphite's actual shader key generation without a
// display or hardware GPU. CTest treats the dropped-draw diagnostics as failures.
int main() {
    dawnProcSetProcs(&dawn::native::GetProcs());
    WGPUInstanceDescriptor descriptor{};
    WGPUInstanceFeatureName timed = WGPUInstanceFeatureName_TimedWaitAny;
    descriptor.requiredFeatureCount = 1;
    descriptor.requiredFeatures = &timed;
    dawn::native::Instance instance(&descriptor);
    WGPURequestAdapterOptions options{};
    options.backendType = WGPUBackendType_Null;
    auto adapters = instance.EnumerateAdapters(&options);
    if (adapters.empty()) {
        std::fprintf(stderr, "Dawn null adapter unavailable\n");
        return 77;
    }

    auto device = adapters.front().CreateDevice();
    if (!device)
        return 1;
    auto queue = wgpuDeviceGetQueue(device);
    auto graphite = mgfx::GraphiteContext::Create(instance.Get(), device, queue);
    wgpuQueueRelease(queue);
    if (!graphite) {
        wgpuDeviceRelease(device);
        return 2;
    }
    auto first = graphite->makeRecorder();
    auto second = graphite->makeRecorder();
    WGPUTextureDescriptor target{};
    target.dimension = WGPUTextureDimension_2D;
    target.size = {180, 180, 1};
    target.mipLevelCount = 1;
    target.sampleCount = 1;
    target.format = WGPUTextureFormat_RGBA8Unorm;
    target.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding |
                   WGPUTextureUsage_CopySrc;
    auto texture = wgpuDeviceCreateTexture(device, &target);
    wgpuDeviceRelease(device);
    if (!texture)
        return 3;

    mgfx::KnobDesign design;
    design.procedural.numTeeth = 16;
    design.procedural.capRadius = .7f;
    design.procedural.pointer = mgfx::PointerStyle::Line;
    design.setPreset(mgfx::MorphologyLayerRole::Cap, 2);
    design.setPreset(mgfx::MorphologyLayerRole::Detail, 11);
    mgfx::MorphologyKnob knob(mgfx::Rect::xywh(0, 0, 180, 180));
    design.apply(knob);

    // Reuse cached layers, change recorders, then round-trip through raster.
    for (auto* recorder : {first.get(), second.get(), first.get()}) {
        auto surface = recorder->makeSwapchainSurface(texture, 180, 180, target.format);
        if (!surface) {
            wgpuTextureRelease(texture);
            return 4;
        }
        mgfx::Canvas2D canvas(surface->getCanvas());
        for (double value : {.2, .8}) {
            knob.setValue(value);
            knob.draw(canvas);
            knob.drawPreview(canvas, mgfx::Rect::xywh(0, 0, 64, 64));
            recorder->snapAndSubmit(true);
        }
        if (recorder == second.get()) {
            auto raster = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(180, 180));
            mgfx::Canvas2D exportCanvas(raster->getCanvas());
            knob.draw(exportCanvas);
        }
    }
    wgpuTextureRelease(texture);
    return 0;
}
