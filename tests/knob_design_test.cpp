#include "../examples/morphology_knobs/stage.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"

#include <cstdio>

#define CHECK(test)                                                           \
    do {                                                                      \
        if (!(test)) {                                                        \
            std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #test); \
            return 1;                                                         \
        }                                                                     \
    } while (false)

int main(int argc, char** argv) {
    using namespace studio;
    auto d = initialDesign();
    CHECK(mgfx::createKnobMaterialShader().isValid());
    CHECK(Design::fromJSON(d.toJSON()).ok());
    CHECK(!Design::fromJSON(R"({"procedural":{"numTeeth":-8}})"));
    CHECK(!Design::fromJSON(R"({"morphology":9001})"));
    CHECK(!Design::fromJSON(R"({"body":{"preset":99}})"));
    CHECK(!Design::fromJSON("not a preset"));
    for (unsigned i = 0; i < 32; ++i) {
        Design a, b;
        a.randomize(i);
        b.randomize(i);
        CHECK(a == b);
        auto loaded = Design::fromJSON(a.toJSON());
        CHECK(loaded && *loaded == a);
        b.randomize(i + 1, false, true, false);
        CHECK(b.procedural == a.procedural);
        CHECK(b.surfaces[0].material.lightAngle == a.surfaces[0].material.lightAngle);
    }

    auto& p = d.procedural;
    p.hasSkirt = true;
    p.gripWidth = .19f;
    p.capRadius = .66f;
    for (int i = 0; i < 5; ++i) {
        p.toothShape = static_cast<mgfx::EdgeFeatureShape>(i);
        auto shape = d.geometry();
        CHECK(shape.numLayers() == 5);
        CHECK(shape.layer(0).role == Role::Skirt);
        CHECK(shape.layer(2).role == Role::Grip);
        CHECK(shape.layer(3).role == Role::Cap);
        CHECK(shape.layer(4).role == Role::Detail);
    }
    for (int i = 0; i < Morph::numPresets(); ++i)
        CHECK(Morph::preset(i).isValid());
    d.blend = .5f;
    auto blend = d.geometry();
    CHECK(blend.isValid() && blend.path().contains(0, 0));
    CHECK(!blend.path().contains(1.05f, 0));
    d.blend = 1;
    CHECK(d.geometry().name() == Morph::preset(d.target).name());
    d.blend = 0;
    CHECK(svg(d).find("<path") != std::string::npos);
    CHECK(cpp(d).find(d.toJSON()) != std::string::npos);

    SkBitmap image;
    image.allocN32Pixels(768, 740);
    SkCanvas canvas(image);
    mgfx::Canvas2D ctx(&canvas);
    Stage stage(nullptr, initialDesign());
    stage.layout(768, 740);
    auto* k = stage.knobs[0];
    auto r = k->bounds();
    auto& widgets = stage.widgets;
    CHECK(widgets.dispatchMouseDown(r.midX(), r.midY(), mgfx::MouseButton::Left, {}));
    widgets.dispatchMouseMove(r.midX(), r.midY() - 12, {});
    widgets.dispatchMouseUp(r.midX(), r.midY() - 12, mgfx::MouseButton::Left, {});
    CHECK(k->value() > .65);
    stage.syncValue(.65);
    stage.search("MOog");
    CHECK(!stage.matches.empty());
    CHECK(stage.hit(30, 90) == stage.matches.front());
    stage.search("");
    CHECK(stage.matches.size() == size_t(Morph::numPresets() + 1));
    int index = 0;
    for (auto view : {View::Designer, View::Gallery, View::Compare}) {
        stage.view = view;
        stage.layout(768, 740);
        stage.draw(ctx);
        if (view != View::Gallery)
            CHECK(image.getColor(int(k->bounds().midX()), int(k->bounds().midY())) !=
                  stage.background);
        if (argc == 2) {
            auto path = std::string(argv[1]) + std::to_string(index++) + ".png";
            SkFILEWStream output(path.c_str());
            CHECK(SkPngEncoder::Encode(&output, image.pixmap(), {}));
        }
    }

    // With no marking the lighting must stay fixed when the body rotates.
    Design plain;
    Knob round(mgfx::Rect::xywh(0, 0, 200, 200));
    plain.procedural.pointer = mgfx::PointerStyle::None;
    plain.apply(round);
    auto sample = [&](double value, int xy) {
        image.eraseColor(0);
        round.setValue(value);
        round.draw(ctx);
        return int(SkColorGetR(image.getColor(xy, xy)));
    };
    CHECK(sample(.5, 50) > sample(.5, 150));
    CHECK(std::abs(sample(.75, 50) - sample(.5, 50)) < 10);
    for (int i = 0; i < Design::materialCount; ++i) {
        plain.setPreset(Role::Body, i);
        plain.apply(round, false);
        CHECK(sample(.5, 100) > 0);
        CHECK(image.getColor(0, 0) == SK_ColorTRANSPARENT);
    }
    return 0;
}
