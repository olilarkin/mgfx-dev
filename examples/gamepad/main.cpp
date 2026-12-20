// Gamepad demo: every connected controller, its inputs, battery, touchpad and
// motion sensors, with rumble and light bar control.
//
//   South (A / Cross)  rumble
//   East  (B / Circle) next light bar colour
//   North (Y / Triangle) motion sensors on/off
//   West  (X / Square) trigger rumble (Xbox One and later)
//
// --virtual attaches a software gamepad that plays itself, for trying the demo
// (and testing MGFX) without a controller.

#include "example_app.h"
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_gamepad.h>

#include "include/core/SkCanvas.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <cmath>
#include <deque>
#include <format>
#include <iostream>
#include <map>
#include <string>

using mgfx::GamepadAxis;
using mgfx::GamepadButton;
namespace gp = mgfx::gamepads;

namespace {

float kDeadZone = 0.12f;  // ImGui panel can change it

struct LogLine {
    std::string text;
    double time;
};

const char* powerText(mgfx::GamepadPower p) {
    switch (p) {
        case mgfx::GamepadPower::OnBattery: return "on battery";
        case mgfx::GamepadPower::NoBattery: return "wired";
        case mgfx::GamepadPower::Charging: return "charging";
        case mgfx::GamepadPower::Charged: return "charged";
        default: return "power unknown";
    }
}

// Drives the virtual gamepad from --virtual through a little routine
void animateVirtual(mgfx::JoystickID id, double t) {
    gp::setVirtualAxis(id, GamepadAxis::LeftX, static_cast<float>(std::cos(t * 1.3)));
    gp::setVirtualAxis(id, GamepadAxis::LeftY, static_cast<float>(std::sin(t * 1.3)));
    gp::setVirtualAxis(id, GamepadAxis::RightX, static_cast<float>(0.6 * std::sin(t * 0.7)));
    gp::setVirtualAxis(id, GamepadAxis::RightY, static_cast<float>(0.6 * std::cos(t * 1.9)));
    gp::setVirtualAxis(id, GamepadAxis::LeftTrigger, static_cast<float>(0.5 + 0.5 * std::sin(t * 2.0)));
    gp::setVirtualAxis(id, GamepadAxis::RightTrigger, static_cast<float>(0.5 + 0.5 * std::cos(t * 1.5)));
    // One button at a time, a quarter second each
    const int step = static_cast<int>(t * 4.0) % 15;
    for (int b = 0; b <= static_cast<int>(GamepadButton::DPadRight); ++b) {
        gp::setVirtualButton(id, static_cast<GamepadButton>(b), b == step);
    }
    const float tx = static_cast<float>(0.5 + 0.4 * std::cos(t * 2.5));
    const float ty = static_cast<float>(0.5 + 0.4 * std::sin(t * 2.5));
    gp::setVirtualTouch(id, std::fmod(t, 3.0) < 2.0, tx, ty);
    gp::sendVirtualSensor(id, mgfx::GamepadSensor::Gyroscope,
                          static_cast<float>(std::sin(t)), static_cast<float>(std::cos(t)), 0.1f);
    gp::sendVirtualSensor(id, mgfx::GamepadSensor::Accelerometer, 0.0f, 9.81f, 0.0f);
}

class GamepadDemo {
public:
    explicit GamepadDemo(mgfx::Window* window, bool virtualPad, bool verbose)
        : window_(window), wantVirtual_(virtualPad), verbose_(verbose) {}

    void onEvent(const mgfx::Event& e) {
        using T = mgfx::Event::Type;
        std::string line;
        switch (e.type) {
            case T::GamepadAdded: {
                auto info = gp::info(e.gdevice.gamepadID);
                line = std::format("connected: {} ({}, slot {})", info ? info->name : "?",
                                   info ? gp::typeName(info->type) : "?", info ? info->slot : -1);
                break;
            }
            case T::GamepadRemoved:
                line = std::format("disconnected: gamepad {}", e.gdevice.gamepadID);
                break;
            case T::GamepadButtonDown:
            case T::GamepadButtonUp: {
                auto info = gp::info(e.gbutton.gamepadID);
                line = std::format("{} {}", gp::buttonDisplayName(info ? info->type : mgfx::GamepadType::Unknown,
                                                                    e.gbutton.button),
                                   e.gbutton.down ? "down" : "up");
                break;
            }
            case T::JoystickAdded:
                if (auto info = gp::info(e.jdevice.joystickID); info && !info->isGamepad) {
                    line = std::format("joystick connected: {} ({} axes, {} buttons, {} hats)", info->name,
                                       info->joystickAxes, info->joystickButtons, info->joystickHats);
                }
                break;
            default:
                break;
        }
        if (!line.empty()) {
            if (verbose_) std::cout << "[gamepad] " << line << "\n";
            log_.push_back({line, time_});
            while (log_.size() > 8) log_.pop_front();
        }
    }

#ifdef MGFX_HAS_IMGUI
    // Settings panel; with Config::imguiGamepadNavigation the controller can
    // drive it too (hold the View/Share/Create button to focus it, d-pad to move)
    void onImGui() {
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 260, 70), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(240, 0), ImGuiCond_FirstUseEver);
        ImGui::Begin("Settings");
        ImGui::SliderFloat("Dead zone", &kDeadZone, 0.0f, 0.5f);
        for (auto id : tracker_.connected()) {
            ImGui::PushID(static_cast<int>(id));
            if (ImGui::Button("Rumble")) gp::rumble(id, 1.0f, 1.0f, 300);
            ImGui::SameLine();
            if (ImGui::Button("Triggers")) gp::rumbleTriggers(id, 1.0f, 1.0f, 300);
            ImGui::SameLine();
            ImGui::Text("pad %d", gp::slot(id));
            ImGui::PopID();
        }
        const bool imguiSeesPad = (ImGui::GetIO().BackendFlags & ImGuiBackendFlags_HasGamepad) != 0;
        ImGui::Text("ImGui gamepad navigation: %s", imguiSeesPad ? "ready" : "no controller");
        if (verbose_ && imguiSeesPad != imguiSawPad_) {
            std::cout << "[gamepad] ImGui sees a controller: " << (imguiSeesPad ? "yes" : "no") << "\n";
        }
        imguiSawPad_ = imguiSeesPad;
        ImGui::End();
    }
#endif

    void onRender(SkCanvas* skCanvas) {
        time_ += 1.0 / 60.0;
        update();

        const float scale = window_->effectiveScale();
        skCanvas->save();
        skCanvas->scale(scale, scale);
        mgfx::Canvas2D ctx(skCanvas);
        const float w = static_cast<float>(window_->width());
        const float h = static_cast<float>(window_->height());

        ctx.setFillStyle("#14161c");
        ctx.fillRect(0, 0, w, h);

        ctx.setFont("bold 18px sans-serif");
        ctx.setFillStyle("#e8e8ee");
        ctx.setTextAlign(mgfx::TextAlign::Left);
        ctx.setTextBaseline(mgfx::TextBaseline::Top);
        ctx.fillText("Game controllers", 20, 16);
        ctx.setFont("13px sans-serif");
        ctx.setFillStyle("#8a8f9c");
        ctx.fillText("A/Cross: rumble   B/Circle: light bar   Y/Triangle: motion sensors   X/Square: trigger rumble",
                     20, 42);

        const auto& ids = tracker_.connected();
        if (ids.empty()) {
            ctx.setFont("16px sans-serif");
            ctx.setFillStyle("#c0c4ce");
            ctx.setTextAlign(mgfx::TextAlign::Center);
            ctx.fillText(gp::available() ? "Connect a controller (in a browser, press one of its buttons)"
                                         : "Starting controller support...",
                         w / 2, h / 2 - 20);
            ctx.setTextAlign(mgfx::TextAlign::Left);
        }

        // Up to four panels, two per row
        const float top = 72;
        const float logHeight = 150;
        const float cols = ids.size() > 1 ? 2.0f : 1.0f;
        const float rows = ids.size() > 2 ? 2.0f : 1.0f;
        const float pw = (w - 20.0f * (cols + 1.0f)) / cols;
        const float ph = (h - top - logHeight - 20.0f * rows) / rows;
        for (size_t i = 0; i < ids.size() && i < 4; ++i) {
            const float x = 20.0f + static_cast<float>(i % 2) * (pw + 20.0f);
            const float y = top + static_cast<float>(i / 2) * (ph + 20.0f);
            drawPad(ctx, ids[i], x, y, pw, ph);
        }

        // Event log
        ctx.setFont("12px monospace");
        float ly = h - logHeight + 10;
        ctx.setFillStyle("#5c6170");
        ctx.fillText("Events", 20, ly);
        ly += 18;
        for (const auto& line : log_) {
            const float age = static_cast<float>(time_ - line.time);
            ctx.setGlobalAlpha(std::max(0.35f, 1.0f - age / 6.0f));
            ctx.setFillStyle("#b7bcc8");
            ctx.fillText(line.text.c_str(), 20, ly);
            ly += 15;
        }
        ctx.setGlobalAlpha(1.0f);

        skCanvas->restore();
        window_->invalidate();
    }

private:
    void update() {
        if (wantVirtual_ && !virtualId_ && gp::available()) {
            virtualId_ = gp::attachVirtualGamepad("MGFX Virtual Gamepad", mgfx::GamepadType::PS5);
            if (verbose_) std::cout << "[gamepad] virtual gamepad " << virtualId_ << "\n";
        }
        if (virtualId_) animateVirtual(virtualId_, time_);

        tracker_.update();
        for (auto id : tracker_.added()) {
            // Light bar starts on the slot's colour
            ledIndex_[id] = static_cast<int>(gp::slot(id)) % 6;
            applyLED(id);
        }
        for (auto id : tracker_.connected()) {
            if (virtualId_ == id) continue;  // it presses everything in turn
            if (tracker_.pressed(id, GamepadButton::South)) {
                gp::rumble(id, 0.6f, 0.3f, 250);
            }
            if (tracker_.pressed(id, GamepadButton::West)) {
                gp::rumbleTriggers(id, 0.7f, 0.7f, 250);
            }
            if (tracker_.pressed(id, GamepadButton::East)) {
                ledIndex_[id] = (ledIndex_[id] + 1) % 6;
                applyLED(id);
            }
            if (tracker_.pressed(id, GamepadButton::North)) {
                const bool on = !gp::sensorEnabled(id, mgfx::GamepadSensor::Gyroscope);
                gp::setSensorEnabled(id, mgfx::GamepadSensor::Gyroscope, on);
                gp::setSensorEnabled(id, mgfx::GamepadSensor::Accelerometer, on);
            }
        }
        if (virtualId_ && !gp::sensorEnabled(virtualId_, mgfx::GamepadSensor::Gyroscope)) {
            gp::setSensorEnabled(virtualId_, mgfx::GamepadSensor::Gyroscope, true);
            gp::setSensorEnabled(virtualId_, mgfx::GamepadSensor::Accelerometer, true);
        }
    }

    static constexpr uint8_t kColours[6][3] = {
        {40, 120, 255}, {255, 60, 60}, {40, 220, 90}, {240, 60, 240}, {255, 180, 0}, {0, 220, 220},
    };

    void applyLED(mgfx::JoystickID id) {
        const auto& c = kColours[ledIndex_[id]];
        gp::setLED(id, c[0], c[1], c[2]);
        gp::setPlayerIndex(id, gp::slot(id));
    }

    void drawPad(mgfx::Canvas2D& ctx, mgfx::JoystickID id, float x, float y, float w, float h) {
        const auto& s = tracker_.state(id);
        auto info = gp::info(id);
        if (!info) return;
        const auto type = info->type;
        const auto& led = kColours[ledIndex_[id]];

        ctx.setFillStyle("#1e2129");
        ctx.beginPath();
        ctx.roundRect(x, y, w, h, 12);
        ctx.fill();
        ctx.setFillStyle(std::format("rgb({},{},{})", led[0], led[1], led[2]).c_str());
        ctx.fillRect(x, y + 12, 4, h - 24);

        // Header
        ctx.setTextAlign(mgfx::TextAlign::Left);
        ctx.setTextBaseline(mgfx::TextBaseline::Top);
        ctx.setFont("bold 14px sans-serif");
        ctx.setFillStyle("#e8e8ee");
        ctx.fillText(std::format("{}  {}", info->slot, info->name).c_str(), x + 16, y + 12, w - 32);
        ctx.setFont("12px sans-serif");
        ctx.setFillStyle("#8a8f9c");
        std::string details = std::format("{} · {:04x}:{:04x} · {} · {}", gp::typeName(type), info->vendor,
                                          info->product,
                                          info->connection == mgfx::GamepadConnection::Wireless ? "wireless"
                                          : info->connection == mgfx::GamepadConnection::Wired ? "wired"
                                                                                                 : "link unknown",
                                          powerText(s.power));
        if (s.batteryPercent >= 0) details += std::format(" {}%", s.batteryPercent);
        if (gp::isVirtual(id)) details += " · virtual";
        ctx.fillText(details.c_str(), x + 16, y + 32, w - 32);

        // Layout inside the panel
        const float cx = x + w / 2;
        const float cy = y + 60 + (h - 60) * 0.5f;
        const float u = std::min(w / 9.0f, (h - 60) / 5.0f);  // unit

        // Shoulders and triggers
        auto bar = [&](float bx, float by, float value, const char* label) {
            ctx.setFillStyle("#2a2e38");
            ctx.fillRect(bx, by, u * 1.6f, u * 0.3f);
            ctx.setFillStyle("#4fa3ff");
            ctx.fillRect(bx, by, u * 1.6f * value, u * 0.3f);
            ctx.setFillStyle("#8a8f9c");
            ctx.setFont("11px sans-serif");
            ctx.fillText(label, bx, by + u * 0.32f);
        };
        bar(cx - u * 3.6f, cy - u * 2.3f, s.leftTrigger(), "LT");
        bar(cx + u * 2.0f, cy - u * 2.3f, s.rightTrigger(), "RT");
        button(ctx, cx - u * 2.8f, cy - u * 1.55f, u * 0.32f, s.button(GamepadButton::LeftShoulder),
               gp::buttonDisplayName(type, GamepadButton::LeftShoulder));
        button(ctx, cx + u * 2.8f, cy - u * 1.55f, u * 0.32f, s.button(GamepadButton::RightShoulder),
               gp::buttonDisplayName(type, GamepadButton::RightShoulder));

        // Sticks
        stick(ctx, cx - u * 2.8f, cy - u * 0.2f, u * 0.75f, s.leftStick(kDeadZone), s.axis(GamepadAxis::LeftX),
              s.axis(GamepadAxis::LeftY), s.button(GamepadButton::LeftStick));
        stick(ctx, cx + u * 1.3f, cy + u * 1.3f, u * 0.75f, s.rightStick(kDeadZone), s.axis(GamepadAxis::RightX),
              s.axis(GamepadAxis::RightY), s.button(GamepadButton::RightStick));

        // D-pad
        const float dx = cx - u * 1.3f, dy = cy + u * 1.3f, d = u * 0.45f;
        button(ctx, dx, dy - d, d * 0.55f, s.button(GamepadButton::DPadUp), "");
        button(ctx, dx, dy + d, d * 0.55f, s.button(GamepadButton::DPadDown), "");
        button(ctx, dx - d, dy, d * 0.55f, s.button(GamepadButton::DPadLeft), "");
        button(ctx, dx + d, dy, d * 0.55f, s.button(GamepadButton::DPadRight), "");

        // Face buttons
        const float fx = cx + u * 2.8f, fy = cy - u * 0.2f, f = u * 0.5f;
        auto face = [&](GamepadButton b, float bx, float by) {
            button(ctx, bx, by, f * 0.55f, s.button(b), gp::buttonDisplayName(type, b));
        };
        face(GamepadButton::North, fx, fy - f);
        face(GamepadButton::South, fx, fy + f);
        face(GamepadButton::West, fx - f, fy);
        face(GamepadButton::East, fx + f, fy);

        // Centre buttons
        button(ctx, cx - u * 0.7f, cy - u * 0.6f, u * 0.2f, s.button(GamepadButton::Back),
               gp::buttonDisplayName(type, GamepadButton::Back));
        button(ctx, cx + u * 0.7f, cy - u * 0.6f, u * 0.2f, s.button(GamepadButton::Start),
               gp::buttonDisplayName(type, GamepadButton::Start));
        button(ctx, cx, cy + u * 0.1f, u * 0.25f, s.button(GamepadButton::Guide),
               gp::buttonDisplayName(type, GamepadButton::Guide));

        // Touchpad
        if (info->touchpadCount > 0) {
            const float tw = u * 1.6f, th = u * 0.8f, tx = cx - tw / 2, ty = cy - u * 1.9f;
            ctx.setFillStyle(s.button(GamepadButton::Touchpad) ? "#3a5f99" : "#2a2e38");
            ctx.beginPath();
            ctx.roundRect(tx, ty, tw, th, 6);
            ctx.fill();
            if (s.touch.down) {
                ctx.setFillStyle("#ffd34f");
                ctx.beginPath();
                ctx.arc(tx + s.touch.x * tw, ty + s.touch.y * th, 4, 0, 6.2832f);
                ctx.fill();
            }
        }

        // Motion
        ctx.setFont("11px monospace");
        ctx.setFillStyle("#8a8f9c");
        float my = y + h - 34;
        if (auto g = gp::sensorData(id, mgfx::GamepadSensor::Gyroscope)) {
            ctx.fillText(std::format("gyro  {:+.2f} {:+.2f} {:+.2f} rad/s", (*g)[0], (*g)[1], (*g)[2]).c_str(),
                         x + 16, my);
        } else if (info->hasGyroscope) {
            ctx.fillText("gyro off (press Y / Triangle)", x + 16, my);
        }
        my += 14;
        if (auto a = gp::sensorData(id, mgfx::GamepadSensor::Accelerometer)) {
            ctx.fillText(std::format("accel {:+.2f} {:+.2f} {:+.2f} m/s²", (*a)[0], (*a)[1], (*a)[2]).c_str(),
                         x + 16, my);
        }
        if (gp::isVirtual(id)) {
            auto out = gp::virtualOutput(id);
            ctx.fillText(std::format("led {} {} {}  player {}", out.led[0], out.led[1], out.led[2], out.playerIndex)
                             .c_str(),
                         x + w - 190, y + h - 20);
        }
    }

    static void button(mgfx::Canvas2D& ctx, float x, float y, float r, bool down, const std::string& label) {
        ctx.setFillStyle(down ? "#4fa3ff" : "#2a2e38");
        ctx.beginPath();
        ctx.arc(x, y, r, 0, 6.2832f);
        ctx.fill();
        if (!label.empty()) {
            ctx.setFillStyle(down ? "#ffffff" : "#9aa0ad");
            ctx.setFont(std::format("{}px sans-serif", static_cast<int>(std::max(9.0f, r * 0.75f))).c_str());
            ctx.setTextAlign(mgfx::TextAlign::Center);
            ctx.setTextBaseline(mgfx::TextBaseline::Middle);
            ctx.fillText(label.c_str(), x, y);
            ctx.setTextAlign(mgfx::TextAlign::Left);
            ctx.setTextBaseline(mgfx::TextBaseline::Top);
        }
    }

    static void stick(mgfx::Canvas2D& ctx, float x, float y, float r, mgfx::GamepadState::Stick filtered, float rawX,
                      float rawY, bool clicked) {
        ctx.setFillStyle("#2a2e38");
        ctx.beginPath();
        ctx.arc(x, y, r, 0, 6.2832f);
        ctx.fill();
        // Dead zone
        ctx.setStrokeStyle("#3a3f4c");
        ctx.setLineWidth(1);
        ctx.beginPath();
        ctx.arc(x, y, r * kDeadZone, 0, 6.2832f);
        ctx.stroke();
        // Raw position (small) and filtered (large)
        ctx.setFillStyle("#5c6170");
        ctx.beginPath();
        ctx.arc(x + rawX * r, y + rawY * r, 3, 0, 6.2832f);
        ctx.fill();
        ctx.setFillStyle(clicked ? "#ffd34f" : "#4fa3ff");
        ctx.beginPath();
        ctx.arc(x + filtered.x * r * 0.8f, y + filtered.y * r * 0.8f, r * 0.3f, 0, 6.2832f);
        ctx.fill();
    }

    mgfx::Window* window_;
    bool wantVirtual_;
    bool verbose_;
    mgfx::JoystickID virtualId_ = 0;
    mgfx::GamepadTracker tracker_;
    std::map<mgfx::JoystickID, int> ledIndex_;
    std::deque<LogLine> log_;
    double time_ = 0.0;
    bool imguiSawPad_ = false;
};

} // namespace

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("gamepad_demo", "Game controllers: input, rumble, light bar, touchpad, motion sensors");
    bool virtualPad = false;
    bool verbose = false;
    std::string mappings;
    args.addFlag("virtual", 'V', "Attach a virtual gamepad that plays itself", &virtualPad);
    args.clearShortName('v');  // -v is --video by default
    args.addFlag("verbose", 'v', "Print controller events", &verbose);
    args.addString("mappings", 'm', "Load gamepad mappings (gamecontrollerdb.txt)", &mappings);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    if (!mappings.empty()) {
        int n = gp::addMappingsFromFile(mappings);
        std::cout << "Loaded " << n << " gamepad mappings\n";
    }

    mgfx::Config config;
    config.title = "MGFX Gamepad Demo";
    config.width = 900;
    config.height = 640;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
    config.imguiGamepadNavigation = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;
    auto* window = ctx->windows()[0];

    GamepadDemo demo(window, virtualPad, verbose);
    window->setSkiaRenderCallback([&](SkCanvas* canvas) { demo.onRender(canvas); });
    window->setEventCallback([&](const mgfx::Event& e) { demo.onEvent(e); });
#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() { demo.onImGui(); });
#endif

    ctx->run(args.toRunOptions());
    return 0;
}
