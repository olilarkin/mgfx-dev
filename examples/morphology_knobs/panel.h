#pragma once

#include "mgfx_dialogs.h"

#include "stage.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <climits>
#include <numbers>

namespace studio {
class Panel {
    Stage& stage;
    Design& d;
    std::vector<Design> past, future;
    std::optional<Design> editStart;
    int seed = 42, layer = 0, pixels = 128, frames = 101;
    bool lockShape = false, lockFinish = false, lockLight = false;
    char filter[96]{};
    std::string status;

    static bool slider(const char* title, float* value, float lo, float hi,
                       const char* fmt = "%.3f") {
        return ImGui::SliderFloat(title, value, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
    }
    static void slider(const char* title, int* value, int lo, int hi) {
        ImGui::SliderInt(title, value, lo, hi, "%d", ImGuiSliderFlags_AlwaysClamp);
    }

    static void color(const char* label, uint32_t& c) {
        float v[] = {((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f};
        if (ImGui::ColorEdit3(label, v, ImGuiColorEditFlags_NoInputs)) {
            auto pack = [](float f) { return uint32_t(std::clamp(f, 0.f, 1.f) * 255 + .5f); };
            c = 0xff000000u | (pack(v[0]) << 16) | (pack(v[1]) << 8) | pack(v[2]);
        }
    }

    template<class T>
    static void choice(const char* label, T& mode, const char* options) {
        int i = int(mode);
        if (ImGui::Combo(label, &i, options))
            mode = static_cast<T>(i);
    }

    static void shapePicker(const char* label, int& id, int first) {
        if (ImGui::BeginCombo(label, name(id))) {
            for (int i = first; i < Morph::numPresets(); ++i) {
                if (ImGui::Selectable(name(i), i == id))
                    id = i;
                if (id == i)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    void geometry() {
        shapePicker("Source", d.morphology, -1);
        shapePicker("Target", d.target, 0);
        slider("Blend", &d.blend, 0, 1, "%.3f");
        if (d.blend > 0 && d.blend < 1)
            ImGui::TextWrapped("Blending outlines only. Enable the indicator to mark the value.");
        if (d.morphology >= 0)
            return;
        auto& p = d.procedural;
        ImGui::SeparatorText("Body");
        choice("Form", p.shape, "Round\0Chicken head\0Asymmetric\0");
        if (p.shape == mgfx::KnobShape::Round) {
            slider("Teeth", &p.numTeeth, 0, 96);
            if (p.numTeeth > 0) {
                choice("Edge", p.toothShape,
                       "Rectangular\0Rounded\0Triangular\0Sinusoidal\0Scalloped\0");
                slider("Depth", &p.toothDepth, .01f, .45f);
                slider("Duty", &p.toothDuty, .05f, .95f);
            }
        }
        if (p.shape != mgfx::KnobShape::Asymmetric)
            slider("Edge radius", &p.edgeRounding, 0, .2f);
        ImGui::Checkbox("Skirt", &p.hasSkirt);
        if (p.hasSkirt)
            slider("Skirt width", &p.skirtWidth, .01f, .45f);
        slider("Grip width", &p.gripWidth, 0, .5f);
        slider("Cap radius", &p.capRadius, 0, 1);
        slider("Inner ratio", &p.innerRadiusRatio, .2f, 1);
        ImGui::SeparatorText("Marking");
        choice("Pointer", p.pointer, "None\0Notch\0Line\0Dot\0Arrow\0");
        using Pointer = mgfx::PointerStyle;
        if (p.pointer != Pointer::None) {
            slider("Length", &p.pointerSize, .025f, .95f);
            if (p.pointer != Pointer::Notch) {
                slider("Inset", &p.pointerInset, 0, .6f);
                ImGui::Checkbox("Show detail", &d.showDetail);
            }
            if (p.pointer != Pointer::Dot) {
                slider("Width", &p.pointerWidth, .01f, .35f);
                slider("Corner radius", &p.cornerRadius, 0, .2f);
            }
        }
    }

    void finishes() {
        ImGui::Combo("Layer", &layer, "Body\0Detail / pointer\0Skirt\0Grip\0Cap\0");
        auto role = static_cast<Role>(layer);
        if (layer != 0) {
            bool present = false;
            const auto& m = stage.knobs[0]->morphology();
            for (int i = 0; i < m.numLayers(); ++i)
                if (m.layer(i).role == role)
                    present = true;
            if (!present)
                ImGui::TextWrapped("Layer absent from current shape.");
            if (!d.surfaces[0].preset)
                ImGui::TextWrapped("Choose a body material to shade layers.");
        }
        auto& s = d.surfaces[layer];
        auto label = [&](int i) {
            if (i == 0 && layer != 0)
                return role == Role::Detail ? "Paint" : "Inherit body";
            return Design::materialName(i);
        };
        if (ImGui::BeginCombo("Finish", label(s.preset))) {
            for (int i = 0; i < Design::materialCount; ++i)
                if (ImGui::Selectable(label(i), s.preset == i))
                    d.setPreset(role, i);
            ImGui::EndCombo();
        }
        if (role == Role::Detail) {
            ImGui::Checkbox("Show detail", &d.showDetail);
            if (ImGui::Button("Engrave")) {
                d.setPreset(role, 5);
                s.material.relief = -1;
                s.material.bevelSize = .026f;
            }
            ImGui::SameLine();
            if (ImGui::Button("Paint"))
                d.setPreset(role, 0);
            ImGui::SameLine();
            if (ImGui::Button("Light"))
                d.setPreset(role, 11);
        }
        if (s.preset == 0) {
            if (role == Role::Body)
                color("Body", d.bodyColor);
            if (role == Role::Detail)
                color("Ink", d.detailColor);
            return;
        }
        auto& m = s.material;
        color("Base", m.baseColor);
        ImGui::SameLine();
        color("Specular", m.specularColor);
        slider("Metallic", &m.metallic, 0, 1);
        slider("Roughness", &m.roughness, 0, 1);
        slider("Grain", &m.noiseAmount, 0, .25f);
        slider("Rim", &m.rimLight, 0, 1);
        if (m.finish == mgfx::KnobFinish::Knurled || m.finish == mgfx::KnobFinish::Grooved)
            slider("Frequency", &m.grooves, 2, 100, "%.0f");
        ImGui::SeparatorText("Profile");
        slider("Relief", &m.relief, -2, 2);
        slider("Dome", &m.domeHeight, 0, 2);
        slider("Flat centre", &m.capSize, 0, 1);
        choice("Bevel", m.bevelTechnique, "Smooth\0Chisel hard\0Chisel soft\0");
        slider("Bevel width", &m.bevelSize, 0, .4f);
        slider("Bevel depth", &m.bevelDepth, 0, 4);
        slider("Curvature", &m.bevelProfile, -1, 1);
    }

    void lighting() {
        auto& m = d.surfaces[0].material;
        ImGui::TextDisabled("Drag the light across the dome");
        constexpr float radius = 63, rad = std::numbers::pi_v<float> / 180;
        auto pos = ImGui::GetCursorScreenPos();
        ImVec2 center(pos.x + radius + 7, pos.y + radius + 7);
        ImGui::InvisibleButton("Lamp", {2 * radius + 14, 2 * radius + 14});
        if (ImGui::IsItemActive()) {
            auto cursor = ImGui::GetMousePos();
            float x = cursor.x - center.x, y = cursor.y - center.y;
            m.lightAngle = std::clamp(std::atan2(x, -y) / rad, -180.f, 180.f);
            m.lightElevation = std::acos(std::min(1.f, std::hypot(x, y) / radius)) / rad;
        }
        auto* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(center, radius, IM_COL32(29, 31, 34, 255));
        for (float r : {radius, radius * .5f})
            dl->AddCircle(center, r, IM_COL32(100, 103, 109, 255));
        float distance = std::cos(m.lightElevation * rad) * radius;
        ImVec2 point(center.x + std::sin(m.lightAngle * rad) * distance,
                     center.y - std::cos(m.lightAngle * rad) * distance);
        dl->AddLine(center, point, IM_COL32(200, 190, 170, 255));
        dl->AddCircleFilled(point, 6, IM_COL32(255, 178, 93, 255));
        slider("Angle", &m.lightAngle, -180, 180, "%.1f");
        slider("Elevation", &m.lightElevation, 0, 90, "%.1f");
        slider("Ambient", &m.ambientStrength, 0, 1);
        slider("Shadow", &m.shadowOpacity, 0, 1);
        slider("Blur", &m.shadowBlur, 0, 30);
        slider("Distance", &m.shadowDistance, 0, 25);
    }

    void markings() {
        ImGui::Checkbox("Show detail", &d.showDetail);
        ImGui::Checkbox("Value arc", &d.showArc);
        ImGui::Checkbox("Indicator", &d.showIndicator);
        ImGui::Checkbox("Focus ring", &d.showFocus);
        color("Detail", d.detailColor);
        color("Track", d.trackColor);
        color("Accent", d.accentColor);
        slider("Body scale", &d.bodyScale, .2f, 1);
        slider("Track radius", &d.trackRadius, 0, 1);
        slider("Track width", &d.trackWidth, .1f, 10);
    }

    void files(mgfx::Window* window) {
#ifndef __EMSCRIPTEN__
        using namespace mgfx::dialogs;
        auto file = [&](const char* ext, bool open = false) {
            auto* sdl = window->sdlWindow();
            void* native = sdl;
#ifdef __APPLE__
            native = SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
                                            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#elif defined(_WIN32)
            native = SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
                                            SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#endif
            DialogContext dialogs(native);
            return dialogs.promptForFile(open ? FileDialogMode::Open : FileDialogMode::Save, ext,
                                         open ? fs::path{} : fs::path(std::string("knob.") + ext));
        };
        auto report = [&](bool ok) { status = ok ? "Saved" : "Could not save file"; };
        if (ImGui::Button("Load JSON")) {
            if (auto path = file("json", true)) {
                auto preset = load(*path);
                if (preset)
                    d = *preset;
                status = preset ? "Loaded" : preset.error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Save JSON"))
            if (auto path = file("json"))
                report(save(*path, d.toJSON()));
        if (ImGui::Button("Copy C++"))
            status = setClipboardText(cpp(d)) ? "Copied C++" : "Clipboard unavailable";
        ImGui::SameLine();
        if (ImGui::Button("Export SVG"))
            if (auto path = file("svg"))
                report(save(*path, svg(d)));
        slider("Pixels", &pixels, 16, 512);
        slider("Frames", &frames, 1, 128);
        if (ImGui::Button("Export PNG"))
            if (auto path = file("png"))
                report(filmstrip(*path, d, pixels, frames, stage.knobs[0]->value()));
        ImGui::TextWrapped(
            "Vertical strip, minimum to maximum. Use one frame for the displayed value.");
#else
        (void)window;
        ImGui::TextWrapped("Native file export is available in the desktop app.");
#endif
        ImGui::TextWrapped("%s", status.c_str());
    }

    void record(const Design& before) {
        if (before == d)
            return;
        if (past.size() == 100)
            past.erase(past.begin());
        past.push_back(before);
        future.clear();
    }
    void history(const char* title, std::vector<Design>& from, std::vector<Design>& to) {
        ImGui::BeginDisabled(from.empty());
        if (ImGui::Button(title) && !from.empty()) {
            to.push_back(d);
            d = from.back();
            from.pop_back();
        }
        ImGui::EndDisabled();
    }

public:
    explicit Panel(Stage& s) : stage(s), d(s.designs[0]) {}
    void select(int id) {
        auto old = d;
        d.morphology = id;
        d.blend = 0;
        record(old);
        stage.view = View::Designer;
    }

    void draw(mgfx::Window* window, float width) {
        ImGui::SetNextWindowPos({window->width() - width, 0});
        ImGui::SetNextWindowSize({width, float(window->height())});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {15, 15});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {7, 5});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4);
        ImGui::Begin("Knob designer", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::PushItemWidth(-116);
        for (auto mode : {View::Designer, View::Gallery, View::Compare}) {
            if (mode != View::Designer)
                ImGui::SameLine();
            if (mode == stage.view)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.68f, .32f, .11f, 1));
            bool clicked = ImGui::Button(mode == View::Designer  ? "Designer"
                                         : mode == View::Gallery ? "Gallery"
                                                                 : "Compare");
            if (mode == stage.view)
                ImGui::PopStyleColor();
            if (clicked)
                stage.view = mode;
        }
        ImGui::Separator();
        history("Undo", past, future);
        ImGui::SameLine();
        history("Redo", future, past);
        auto before = d;
        ImGui::SameLine();
        if (ImGui::Button("Reset"))
            d = initialDesign();
        if (stage.view == View::Gallery) {
            if (ImGui::InputTextWithHint("Search", "Name or brand", filter, sizeof(filter)))
                stage.search(filter);
            if (ImGui::Button("Previous"))
                stage.page = std::max(0, stage.page - 1);
            ImGui::SameLine();
            if (ImGui::Button("Next"))
                stage.page = std::min(stage.pages() - 1, stage.page + 1);
            ImGui::TextWrapped(
                "Select a silhouette to edit it. Scroll over the grid to turn pages.");
        } else {
            if (stage.view == View::Compare) {
                ImGui::TextWrapped("Edit A. All three share the value and lighting.");
                for (int i = 1; i <= 2; ++i) {
                    if (ImGui::Button(i == 1 ? "Pin A to B" : "Pin A to C"))
                        stage.designs[i] = d;
                    ImGui::SameLine();
                    if (ImGui::Button(i == 1 ? "Recall B" : "Recall C"))
                        d = stage.designs[i];
                }
            }
            float value = float(stage.knobs[0]->value());
            if (slider("Value", &value, 0, 1))
                stage.syncValue(value);
            slider("Size", &stage.size, 32, 680, "%.0f");
            if (stage.view == View::Designer)
                ImGui::Checkbox("Preview sizes", &stage.previews);
            if (ImGui::BeginTabBar("Inspector")) {
                if (ImGui::BeginTabItem("Shape")) {
                    geometry();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Material")) {
                    finishes();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Light")) {
                    lighting();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Marks")) {
                    markings();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::Separator();
            if (ImGui::CollapsingHeader("Variations")) {
                ImGui::InputInt("Seed", &seed);
                ImGui::TextDisabled("Lock");
                ImGui::Checkbox("Shape", &lockShape);
                ImGui::SameLine();
                ImGui::Checkbox("Finish", &lockFinish);
                ImGui::SameLine();
                ImGui::Checkbox("Light", &lockLight);
                if (ImGui::Button("Generate"))
                    d.randomize(uint32_t(seed), !lockShape, !lockFinish, !lockLight);
                ImGui::SameLine();
                if (ImGui::Button("Next seed")) {
                    seed = seed == INT_MAX ? 0 : seed + 1;
                    d.randomize(uint32_t(seed), !lockShape, !lockFinish, !lockLight);
                }
            }
            if (ImGui::CollapsingHeader("Presets and export"))
                files(window);
        }
        ImGui::Separator();
        color("Panel", stage.background);
        ImGui::SameLine();
        if (ImGui::Button("Dark"))
            stage.background = 0xff27292c;
        ImGui::SameLine();
        if (ImGui::Button("Light##bg"))
            stage.background = 0xffe6e5e1;
        ImGui::TextDisabled("Drag vertically. Shift or Alt for fine control.");
        ImGui::PopItemWidth();
        ImGui::End();
        ImGui::PopStyleVar(3);
        if (before != d && !editStart)
            editStart = before;
        if (editStart && !ImGui::IsAnyItemActive()) {
            record(*editStart);
            editStart.reset();
        }
    }
};
}  // namespace studio
