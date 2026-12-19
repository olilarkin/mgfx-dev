#include "exports.h"

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace studio {
mgfx::Result<Design> load(const fs::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input)
        return {{}, "Cannot open preset"};
    auto size = input.tellg();
    if (size < 0 || size > 65536)
        return {{}, "Invalid preset size"};
    std::string text(static_cast<size_t>(size), '\0');
    if (!input.seekg(0).read(text.data(), size))
        return {{}, "Cannot read preset"};
    return Design::fromJSON(text);
}

bool save(const fs::path& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    return out.good();
}

std::string cpp(const Design& d) {
    return R"cpp(#include <mgfx/mgfx_knob_design.h>

mgfx::MorphologyKnob* makeKnob(mgfx::Container& root, mgfx::Rect bounds, int parameter) {
    auto design = mgfx::KnobDesign::fromJSON(R"knob()cpp" +
           d.toJSON() + R"cpp()knob");
    if (!design) return nullptr;
    auto* knob = root.createChild<mgfx::MorphologyKnob>(bounds, parameter);
    design->apply(*knob);
    return knob;
}
)cpp";
}

std::string svg(const Design& design) {
    auto morph = design.geometry();
    std::ostringstream s;
    s << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"-1 -1 2 2\">\n";
    for (int i = 0; i < morph.numLayers(); ++i) {
        const auto& layer = morph.layer(i);
        bool detail = layer.role == Role::Detail;
        if (detail && !design.showDetail)
            continue;
        const auto& body = design.surfaces[0];
        const auto& surface = design.surfaces[static_cast<size_t>(layer.role)];
        auto color = body.preset ? body.material.baseColor : design.bodyColor;
        if (detail)
            color = design.detailColor;
        if (surface.preset && body.preset)
            color = surface.material.baseColor;
        auto rule = layer.path.getFillType() == mgfx::PathFillType::EvenOdd ? "evenodd" : "nonzero";
        s << "  <path fill=\"#" << std::hex << std::setw(6) << std::setfill('0')
          << (color & 0xffffff) << "\" fill-rule=\"" << rule << "\" d=\""
          << layer.path.toSVGString() << "\"/>\n";
    }
    return s.str() + "</svg>\n";
}

bool filmstrip(const fs::path& path, const Design& design, int size, int frames, double value) {
    if (size < 8 || size > 2048 || frames < 1 || frames > 512 ||
        int64_t(size) * size * frames > 32 * 1024 * 1024)
        return false;
    SkBitmap image;
    if (!image.tryAllocN32Pixels(size, size * frames))
        return false;
    image.eraseColor(SK_ColorTRANSPARENT);
    SkCanvas canvas(image);
    mgfx::Canvas2D ctx(&canvas);
    Knob knob(mgfx::Rect::xywh(0, 0, float(size), float(size)));
    design.apply(knob);
    for (int i = 0; i < frames; ++i) {
        canvas.save();
        canvas.translate(0, float(i * size));
        canvas.clipRect(SkRect::MakeWH(float(size), float(size)));
        knob.setValue(frames == 1 ? value : double(i) / (frames - 1));
        knob.draw(ctx);
        canvas.restore();
    }
    SkDynamicMemoryWStream stream;
    if (!SkPngEncoder::Encode(&stream, image.pixmap(), {}))
        return false;
    auto data = stream.detachAsData();
    return save(path, std::string(static_cast<const char*>(data->data()), data->size()));
}
}  // namespace studio
