#pragma once

#include "mgfx_widget_context.h"

#include "exports.h"
#include "include/core/SkCanvas.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <vector>

namespace studio {
enum class View { Designer, Gallery, Compare };

inline const char* name(int id) {
    return id < 0 ? "Procedural" : Morph::presetName(id);
}

inline Design initialDesign() {
    Design d;
    auto& p = d.procedural;
    p.numTeeth = 28;
    p.toothDepth = .065f;
    p.pointer = mgfx::PointerStyle::Line;
    p.pointerInset = .2f;
    p.pointerSize = .46f;
    p.cornerRadius = .025f;
    p.capRadius = .8f;
    d.setPreset(Role::Cap, 2);
    d.detailColor = 0xff25272b;
    d.showArc = true;
    return d;
}

// The interactive window and the raster proof sheet share the same layout.
struct Stage {
    mgfx::WidgetContext widgets;
    std::array<Knob*, 3> knobs{};
    std::array<Design, 3> designs;
    std::array<std::optional<Design>, 3> applied;
    View view = View::Designer;
    uint32_t background = 0xffe6e5e1;
    float size = 340;
    bool previews = true;
    std::vector<int> matches;
    int page = 0, columns = 1, rows = 1;
    float width = 0, height = 0;
    bool showSizes = false;

    Stage(mgfx::Window* window, const Design& design) : widgets(window) {
        designs[0] = design;
        designs[1] = initialDesign();
        designs[1].setPreset(Role::Cap, 7);
        designs[1].setPreset(Role::Detail, 11);
        designs[2].morphology = 43;
        designs[2].showIndicator = true;
        designs[2].detailColor = 0xff523626;
        designs[2].setPreset(Role::Body, 6);
        for (auto& k : knobs) {
            k = widgets.root()->createChild<Knob>(mgfx::Rect::xywh(0, 0, 100, 100));
            k->setValue(.65);
            k->setHideCursorOnDrag(false);
        }
        search("");
    }

    void search(std::string query) {
        auto lower = [](std::string& str) {
            for (auto& c : str)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        };
        lower(query);
        matches.clear();
        for (int i = -1; i < Morph::numPresets(); ++i) {
            std::string label = name(i);
            lower(label);
            if (label.find(query) != std::string::npos)
                matches.push_back(i);
        }
        page = 0;
    }

    int pages() const {
        return std::max(1, (int(matches.size()) + rows * columns - 1) / (rows * columns));
    }
    int hit(float x, float y) const {
        if (x < 0 || y < 56 || x >= width || y >= height - 40)
            return -2;
        int col = int(x * columns / width), row = int((y - 56) * rows / (height - 96));
        int pos = (page * rows + row) * columns + col;
        return pos < int(matches.size()) ? matches[pos] : -2;
    }
    void syncValue(double v) {
        for (auto* k : knobs)
            if (k->value() != v)
                k->setValue(v);
    }

    void layout(float w, float h) {
        width = std::max(1.f, w);
        height = std::max(1.f, h);
        widgets.root()->setBounds(mgfx::Rect::xywh(0, 0, width, height));
        columns = std::max(1, int(width / 144));
        rows = std::max(1, int((height - 96) / 138));
        page = std::clamp(page, 0, pages() - 1);
        showSizes = previews && view == View::Designer && width >= 440 && height >= 475;
        int n = view == View::Compare ? 3 : 1;
        float slot = width / n;
        float available = height - (showSizes ? 210 : 48);
        float side = std::max(8.f, std::min({slot - 16, available - 24, size}));
        for (int i = 0; i < 3; ++i) {
            auto* k = knobs[i];
            bool hidden = view == View::Gallery || i >= n;
            if (k->isHidden() != hidden)
                k->setHidden(hidden);
            if (hidden)
                continue;
            auto current = designs[i];
            if (i != 0) {
                auto& m = current.surfaces[0].material;
                auto& light = designs[0].surfaces[0].material;
                m.lightAngle = light.lightAngle;
                m.lightElevation = light.lightElevation;
                m.ambientStrength = light.ambientStrength;
            }
            const auto& prev = applied[i];
            if (!prev || *prev != current) {
                bool geometry = !prev || prev->procedural != current.procedural ||
                                prev->morphology != current.morphology ||
                                prev->blend != current.blend || prev->target != current.target;
                current.apply(*k, geometry);
                k->setTag(i == 0 ? current.morphology : 1000 + i);
                k->setName(i == 0 ? name(current.morphology) : (i == 1 ? "B" : "C"));
                applied[i] = current;
            }
            k->setBounds(mgfx::Rect::xywh(slot * (i + .5f) - side * .5f, (available - side) * .5f,
                                          side, side));
        }
    }

    void draw(mgfx::Canvas2D& c) {
        c.setFillStyle(background);
        c.fillRect(0, 0, width, height);
        bool dark =
            ((background >> 16) & 255) * 3 + ((background >> 8) & 255) * 6 + (background & 255) <
            1300;
        uint32_t ink = dark ? 0xfff0f1f3 : 0xff202328;
        uint32_t muted = dark ? 0xffb6bbc3 : 0xff555960;
        auto label = [&](std::string text, float x, float y, uint32_t color, float maxWidth) {
            c.setFillStyle(color);
            c.setTextAlign(mgfx::TextAlign::Center);
            c.fillText(text.c_str(), x, y, std::max(1.f, maxWidth));
        };
        c.setFont("13px sans-serif");
        if (view == View::Gallery) {
            label(std::to_string(matches.size()) + " silhouettes", width / 2, 33, ink, width);
            if (matches.empty())
                label("No matching silhouettes", width / 2, height / 2, muted, width);
            float w = width / columns, h = (height - 96) / rows;
            for (int j = 0; j < rows * columns; ++j) {
                int pos = page * rows * columns + j;
                if (pos >= int(matches.size()))
                    break;
                int id = matches[pos];
                float x = (j % columns + .5f) * w, y = 56 + (j / columns + .5f) * h;
                float r = std::max(2.f, std::min(w, h) * .31f);
                const auto& m = id < 0 ? proceduralThumbnail() : Morph::preset(id);
                c.save();
                c.translate(x, y - 12);
                c.scale(r, r);
                for (int l = 0; l < m.numLayers(); ++l) {
                    const auto& layer = m.layer(l);
                    c.setFillStyle(layer.role == Role::Detail ? background : ink);
                    c.fill(layer.path, layer.path.getFillType() == mgfx::PathFillType::EvenOdd
                                           ? mgfx::FillRule::EvenOdd
                                           : mgfx::FillRule::NonZero);
                }
                c.restore();
                label(name(id), x, y + h * .4f, muted, w - 14);
                if (id == designs[0].morphology) {
                    c.setFillStyle(0xffde7839);
                    c.fillRect(x - 19, y + h * .46f, 38, 3);
                }
            }
            label(std::to_string(page + 1) + "  /  " + std::to_string(pages()), width / 2,
                  height - 16, muted, width);
            return;
        }

        widgets.drawAll(c);
        int n = view == View::Compare ? 3 : 1;
        float slot = width / n;
        for (int i = 0; i < n; ++i) {
            auto& d = designs[i];
            auto b = knobs[i]->bounds();
            float x = b.midX(), y = b.bottom + 23;
            std::string text = n == 3 ? std::string(1, char('A' + i)) + "   " : "";
            text += name(d.morphology);
            if (d.blend > 0)
                text += " + " + std::string(name(d.target));
            label(text, x, y, ink, slot - 12);
            auto cap = d.surfaces[static_cast<size_t>(Role::Cap)].preset;
            bool capVisible = d.morphology < 0 && d.procedural.capRadius > 0 && d.blend == 0 &&
                              d.surfaces[0].preset && cap;
            label(std::string(Design::materialName(capVisible ? cap : d.surfaces[0].preset)) +
                      "    /    " + std::to_string(int(std::round(knobs[i]->value() * 100))) + "%",
                  x, y + 21, muted, slot - 12);
        }
        if (showSizes) {
            c.setFillStyle(dark ? 0xff44464a : 0xffcccbc7);
            c.fillRect(30, height - 174, width - 60, 1);
            // Reuse the production widget's cached contours and lighting.
            auto* k = knobs[0];
            float x = (width - 416) * .5f;
            for (int pixels : {32, 48, 64, 128}) {
                float side = float(pixels);
                x += side * .5f + 18;
                k->drawPreview(
                    c, mgfx::Rect::xywh(x - side * .5f, height - 99 - side * .5f, side, side));

                label(std::to_string(pixels) + " px", x, height - 13, muted, 80);
                x += side * .5f + 18;
            }
        }
    }

private:
    const Morph& proceduralThumbnail() {
        if (!last || *last != designs[0].procedural) {
            last = designs[0].procedural;
            thumbnail = mgfx::buildProceduralKnob(*last);
        }
        return thumbnail;
    }
    Morph thumbnail;
    std::optional<mgfx::ProceduralKnobParams> last;
};
}  // namespace studio
