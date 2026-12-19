#include "mgfx_knob_field.h"

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/gpu/graphite/Image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mgfx {
namespace {

// Six pixels of padding keep the entire zero contour inside the grid.
// The map is independent of the display scale, rotation, size and lighting.
constexpr int side = 384;
constexpr int count = side * side;
constexpr float scale = side / 2 - 6;
constexpr float origin = side / 2 - 0.5f;

// Signed chamfer distance in texels, positive inside. Seed the transform
// with fractional coverage to avoid terraces at shallow angles.
std::vector<float> distances(const Path2D& path) {
    SkBitmap mask;
    mask.allocPixels(SkImageInfo::MakeA8(side, side));
    mask.eraseColor(0);
    SkCanvas canvas(mask);
    canvas.translate(side / 2, side / 2);
    canvas.scale(scale, scale);
    SkPaint paint;
    paint.setAntiAlias(true);
    canvas.drawPath(*path.skPath(), paint);

    std::vector<float> d(count, side);
    const auto alpha = [&](int i) { return *mask.getAddr8(i % side, i / side); };
    for (int i = side + 1; i < count - side - 1; ++i) {
        auto a = alpha(i);
        if (a != 0 && a != 255)
            d[i] = std::abs(a / 255.f - .5f);
        else if (alpha(i - 1) + alpha(i + 1) + alpha(i - side) + alpha(i + side) != 4 * a)
            d[i] = .5f;
    }
    for (int s : {1, -1}) {
        for (int y = 1; y < side - 1; ++y) {
            for (int x = 1; x < side - 1; ++x) {
                int i = s > 0 ? y * side + x : count - 1 - (y * side + x);
                d[i] = std::min({d[i], d[i - s] + 1, d[i - s * side] + 1,
                                 d[i - s * (side + 1)] + 1.414214f,
                                 d[i - s * (side - 1)] + 1.414214f});
            }
        }
    }
    for (int i = 0; i < count; ++i)
        if (alpha(i) < 128)
            d[i] = -d[i];
    return d;
}

Path2D silhouette(const KnobMorphology& m) {
    Path2D p;
    for (int i = 0; i < m.numLayers(); ++i) {
        const auto& layer = m.layer(i);
        if (layer.role != MorphologyLayerRole::Detail)
            p = p.isEmpty() ? layer.path : Path2D::unite(p, layer.path);
    }
    return p;
}

// March the interpolated zero set, using grid-edge IDs to stitch segments
// into separate closed loops. Even-odd fill preserves holes and islands.
Path2D trace(const std::vector<float>& d) {
    struct Edge {
        float x = 0, y = 0;
        int a = -1, b = -1;
    };
    std::vector<Edge> edges(count * 2);
    for (int y = 0; y < side - 1; ++y) {
        for (int x = 0; x < side - 1; ++x) {
            int i = y * side + x;
            const int v[] = {i, i + 1, i + side + 1, i + side, i};
            const int id[] = {2 * i, 2 * (i + 1) + 1, 2 * (i + side), 2 * i + 1};
            int cuts[4], n = 0;
            for (int k = 0; k < 4; ++k) {
                int u = v[k], w = v[k + 1];
                if ((d[u] > 0) == (d[w] > 0))
                    continue;
                float t = d[u] / (d[u] - d[w]);
                auto& e = edges[id[k]];
                e.x = (std::lerp(float(u % side), float(w % side), t) - origin) / scale;
                e.y = (std::lerp(float(u / side), float(w / side), t) - origin) / scale;
                cuts[n++] = id[k];
            }
            if (n == 4 && ((d[i] + d[i + 1] + d[i + side] + d[i + side + 1] > 0) != (d[i] > 0)))
                std::swap(cuts[1], cuts[3]);
            for (int k = 0; k + 1 < n; k += 2) {
                int a = cuts[k], b = cuts[k + 1];
                (edges[a].a < 0 ? edges[a].a : edges[a].b) = b;
                (edges[b].a < 0 ? edges[b].a : edges[b].b) = a;
            }
        }
    }
    Path2D result;
    result.setFillType(PathFillType::EvenOdd);
    for (int i = 0; i < 2 * count; ++i) {
        if (edges[i].a < 0)
            continue;
        result.moveTo(edges[i].x, edges[i].y);
        int prev = -1, j = i;
        while (j >= 0 && edges[j].a >= 0) {
            auto& e = edges[j];
            if (j != i)
                result.lineTo(e.x, e.y);
            int next = e.a == prev ? e.b : e.a;
            e.a = -1;
            prev = j;
            j = next;
        }
        result.closePath();
    }
    return result;
}
}  // namespace

sk_sp<SkShader> knob_detail::contourMap(const Path2D& path, skgpu::graphite::Recorder* recorder) {
    auto d = distances(path);
    // A small separable blur suppresses steps in the normal around diagonals.
    std::vector<float> pass(count);
    for (int step : {1, side}) {
        for (int i = 2 * step; i < count - 2 * step; ++i)
            pass[i] =
                (6 * d[i] + 4 * (d[i - step] + d[i + step]) + d[i - 2 * step] + d[i + 2 * step]) /
                16;
        d.swap(pass);
    }
    SkBitmap map;
    map.allocPixels(SkImageInfo::Make(side, side, kRGBA_8888_SkColorType, kOpaque_SkAlphaType));
    map.eraseColor(SK_ColorBLACK);
    for (int y = 2; y < side - 2; ++y) {
        for (int x = 2; x < side - 2; ++x) {
            const int i = y * side + x;
            auto* p = static_cast<uint8_t*>(map.getAddr(x, y));
            // Smoothed outward gradient and a signed distance with 1/3 texel precision.
            auto normal = [&](int a, int b) {
                float g = 0;
                for (int j : {-b, 0, b})
                    g += (d[i + j - a] - d[i + j + a]) * 2 + d[i + j - 2 * a] - d[i + j + 2 * a];
                return static_cast<uint8_t>(std::clamp(128.f + g * (127.f / 24), 0.f, 255.f));
            };
            p[0] = normal(1, side);
            p[1] = normal(side, 1);
            p[2] = static_cast<uint8_t>(std::clamp(16.5f + d[i] * 3, 0.f, 255.f));
            p[3] = 255;
        }
    }
    map.setImmutable();
    auto image = map.asImage();
    // Graphite needs a texture even when the image is a runtime shader child.
    if (image && recorder)
        image = SkImages::TextureFromImage(recorder, image.get());
    if (!image)
        return nullptr;
    SkMatrix matrix;
    matrix.setScaleTranslate(1 / scale, 1 / scale, -side * .5f / scale, -side * .5f / scale);
    return image->makeRawShader(SkTileMode::kClamp, SkTileMode::kClamp,
                                SkSamplingOptions(SkFilterMode::kLinear), &matrix);
}

KnobMorphology morphKnobSilhouettes(const KnobMorphology& a, const KnobMorphology& b, float mix) {
    if (mix <= 0 || !b.isValid())
        return a;
    if (mix >= 1 || !a.isValid())
        return b;
    auto d = distances(silhouette(a));
    auto other = distances(silhouette(b));
    for (int i = 0; i < count; ++i)
        d[i] = std::lerp(d[i], other[i], mix);
    KnobMorphology result;
    result.addLayer(trace(d), MorphologyLayerRole::Body);
    result.setInnerRadiusRatio(std::lerp(a.innerRadiusRatio(), b.innerRadiusRatio(), mix));
    result.setName("Blend");
    return result;
}
}  // namespace mgfx
