#include "mgfx.h"
#include "example_app.h"

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include <SDL3/SDL_keycode.h>
#include <cmath>

#ifdef MGFX_HAS_SKPARAGRAPH
#include "mgfx_paragraph.h"
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("transparent_demo", "Transparent window demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Transparent Window";
    config.width = 400;
    config.height = 400;
    config.transparent = true;
    config.resizable = false;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    float time = 0.0f;

    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Clear to fully transparent
        canvas->clear(SK_ColorTRANSPARENT);

        float w = static_cast<float>(window->pixelWidth());
        float h = static_cast<float>(window->pixelHeight());
        float cx = w / 2.0f;
        float cy = h / 2.0f;
        float radius = std::min(w, h) * 0.35f;

        // Animate a pulsing circle
        float pulse = 0.9f + 0.1f * std::sin(time * 2.0f);
        float r = radius * pulse;

        // Draw shadow
        SkPaint shadowPaint;
        shadowPaint.setAntiAlias(true);
        shadowPaint.setColor(SkColorSetARGB(80, 0, 0, 0));
        canvas->drawCircle(cx + 5, cy + 5, r, shadowPaint);

        // Draw main circle with gradient-like appearance
        SkPaint paint;
        paint.setAntiAlias(true);

        // Outer ring
        paint.setColor(SkColorSetARGB(220, 100, 150, 255));
        canvas->drawCircle(cx, cy, r, paint);

        // Inner highlight
        paint.setColor(SkColorSetARGB(200, 150, 200, 255));
        canvas->drawCircle(cx - r * 0.1f, cy - r * 0.1f, r * 0.8f, paint);

        // Center highlight
        paint.setColor(SkColorSetARGB(180, 200, 230, 255));
        canvas->drawCircle(cx - r * 0.2f, cy - r * 0.2f, r * 0.5f, paint);

        // Draw text using ParagraphBuilder
#ifdef MGFX_HAS_SKPARAGRAPH
        {
            // Use actual pixel/logical ratio for Windows DPI virtualization
            float displayScale = window->displayScale();
            float actualRatio = static_cast<float>(window->pixelWidth()) / window->width();
            float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
            mgfx::TextStyleSpan style;
            style.fontSize = 18 * scale;
            style.color = 0xFFFFFFFF;  // White (good contrast on light blue circle)

            mgfx::ParagraphBuilder builder;
            builder.pushStyle(style);
            builder.addText("Transparent!");
            auto para = builder.build();
            para->layout(10000.0f);
            // Center the text on the circle - use longestLine() for actual text width
            float textX = cx - para->longestLine() / 2;
            float textY = cy - para->height() / 2;
            para->paint(canvas, textX, textY);
        }
#endif

        time += 1.0f / 60.0f;
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::KeyDown) {
            if (event.key.keycode == SDLK_ESCAPE || event.key.keycode == SDLK_Q) {
                window->close();
            }
        }
    });

    ctx->run(args.toRunOptions());
    return 0;
}

#else

#include <cstdio>
int main(int, char**) {
    printf("Transparent window demo requires MGFX_HAS_GRAPHITE (Skia support)\n");
    return 1;
}

#endif
