#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_svg.h>
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"

int main() {
    static constexpr char svg[] = R"(<svg xmlns="http://www.w3.org/2000/svg"
        width="100%" height="100%"><rect width="100%" height="100%" fill="red"/></svg>)";
    constexpr auto path = "res://sizing.svg";
    mgfx::ResourceManager::registerEmbedded(path, std::as_bytes(std::span(svg, sizeof(svg) - 1)));
    mgfx::ResourceManager resources;
    auto small = resources.loadSVG(path);
    if (!small || !resources.isSVGCached(path)) return 1;
    small.setContainerSize(8, 12);
    auto large = resources.loadSVG(path);
    if (!large) return 2;
    large.setContainerSize(24, 28);
    if (small.containerWidth() != 8 || small.containerHeight() != 12) return 3;
    resources.evictSVG(path);
    if (resources.isSVGCached(path)) return 4;

    SkBitmap image;
    image.allocN32Pixels(32, 32);
    SkCanvas canvas(image);
    canvas.clear(SK_ColorTRANSPARENT);
    large.render(&canvas);
    if (image.getColor(20, 20) != SK_ColorRED) return 5;
    canvas.clear(SK_ColorTRANSPARENT);
    small.render(&canvas);
    if (image.getColor(4, 4) != SK_ColorRED) return 6;
    return image.getColor(20, 20) == SK_ColorTRANSPARENT ? 0 : 7;
}
