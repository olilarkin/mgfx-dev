#include "event_viewer.h"
#include <cstdio>
#include <cstdarg>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

EventViewer::EventViewer(mgfx::Context&) {
    printf("Event Viewer Started\n");
    printf("===================\n");
    printf("Interact with the window to see events.\n");
    printf("Press Escape or close the window to quit.\n\n");
}

EventViewer::~EventViewer() {
    printf("\nEvent Viewer Stopped\n");
}

void EventViewer::onRender(WGPURenderPassEncoder) {
    // Nothing to render - just clear color from render pass
}

void EventViewer::onEvent(const mgfx::Event& event) {
    // Skip high-frequency events unless they're interesting
    if (event.type == mgfx::Event::Type::None) return;

    logEvent(event);

    // Handle quit
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;
        case mgfx::Event::Type::KeyDown:
            // Escape to quit
            if (event.key.keycode == 27) { // SDLK_ESCAPE
                shouldClose_ = true;
            }
            break;
        default:
            break;
    }
}

const char* EventViewer::eventTypeName(mgfx::Event::Type type) {
    switch (type) {
        case mgfx::Event::Type::None: return "None";
        case mgfx::Event::Type::Quit: return "Quit";
        case mgfx::Event::Type::Terminating: return "Terminating";
        case mgfx::Event::Type::LowMemory: return "LowMemory";
        case mgfx::Event::Type::WillEnterBackground: return "WillEnterBackground";
        case mgfx::Event::Type::DidEnterBackground: return "DidEnterBackground";
        case mgfx::Event::Type::WillEnterForeground: return "WillEnterForeground";
        case mgfx::Event::Type::DidEnterForeground: return "DidEnterForeground";
        case mgfx::Event::Type::LocaleChanged: return "LocaleChanged";
        case mgfx::Event::Type::SystemThemeChanged: return "SystemThemeChanged";
        case mgfx::Event::Type::DisplayAdded: return "DisplayAdded";
        case mgfx::Event::Type::DisplayRemoved: return "DisplayRemoved";
        case mgfx::Event::Type::DisplayMoved: return "DisplayMoved";
        case mgfx::Event::Type::DisplayOrientation: return "DisplayOrientation";
        case mgfx::Event::Type::DisplayContentScaleChanged: return "DisplayContentScaleChanged";
        case mgfx::Event::Type::WindowShown: return "WindowShown";
        case mgfx::Event::Type::WindowHidden: return "WindowHidden";
        case mgfx::Event::Type::WindowExposed: return "WindowExposed";
        case mgfx::Event::Type::WindowMoved: return "WindowMoved";
        case mgfx::Event::Type::WindowResized: return "WindowResized";
        case mgfx::Event::Type::WindowPixelSizeChanged: return "WindowPixelSizeChanged";
        case mgfx::Event::Type::WindowMinimized: return "WindowMinimized";
        case mgfx::Event::Type::WindowMaximized: return "WindowMaximized";
        case mgfx::Event::Type::WindowRestored: return "WindowRestored";
        case mgfx::Event::Type::WindowMouseEnter: return "WindowMouseEnter";
        case mgfx::Event::Type::WindowMouseLeave: return "WindowMouseLeave";
        case mgfx::Event::Type::WindowFocusGained: return "WindowFocusGained";
        case mgfx::Event::Type::WindowFocusLost: return "WindowFocusLost";
        case mgfx::Event::Type::WindowCloseRequested: return "WindowCloseRequested";
        case mgfx::Event::Type::WindowDisplayChanged: return "WindowDisplayChanged";
        case mgfx::Event::Type::WindowDisplayScaleChanged: return "WindowDisplayScaleChanged";
        case mgfx::Event::Type::WindowOccluded: return "WindowOccluded";
        case mgfx::Event::Type::WindowEnterFullscreen: return "WindowEnterFullscreen";
        case mgfx::Event::Type::WindowLeaveFullscreen: return "WindowLeaveFullscreen";
        case mgfx::Event::Type::WindowDestroyed: return "WindowDestroyed";
        case mgfx::Event::Type::KeyDown: return "KeyDown";
        case mgfx::Event::Type::KeyUp: return "KeyUp";
        case mgfx::Event::Type::TextEditing: return "TextEditing";
        case mgfx::Event::Type::TextInput: return "TextInput";
        case mgfx::Event::Type::KeymapChanged: return "KeymapChanged";
        case mgfx::Event::Type::KeyboardAdded: return "KeyboardAdded";
        case mgfx::Event::Type::KeyboardRemoved: return "KeyboardRemoved";
        case mgfx::Event::Type::MouseMotion: return "MouseMotion";
        case mgfx::Event::Type::MouseButtonDown: return "MouseButtonDown";
        case mgfx::Event::Type::MouseButtonUp: return "MouseButtonUp";
        case mgfx::Event::Type::MouseWheel: return "MouseWheel";
        case mgfx::Event::Type::MouseAdded: return "MouseAdded";
        case mgfx::Event::Type::MouseRemoved: return "MouseRemoved";
        case mgfx::Event::Type::FingerDown: return "FingerDown";
        case mgfx::Event::Type::FingerUp: return "FingerUp";
        case mgfx::Event::Type::FingerMotion: return "FingerMotion";
        case mgfx::Event::Type::FingerCanceled: return "FingerCanceled";
        case mgfx::Event::Type::PinchBegin: return "PinchBegin";
        case mgfx::Event::Type::PinchUpdate: return "PinchUpdate";
        case mgfx::Event::Type::PinchEnd: return "PinchEnd";
        case mgfx::Event::Type::PenProximityIn: return "PenProximityIn";
        case mgfx::Event::Type::PenProximityOut: return "PenProximityOut";
        case mgfx::Event::Type::PenDown: return "PenDown";
        case mgfx::Event::Type::PenUp: return "PenUp";
        case mgfx::Event::Type::PenMotion: return "PenMotion";
        case mgfx::Event::Type::PenButtonDown: return "PenButtonDown";
        case mgfx::Event::Type::PenButtonUp: return "PenButtonUp";
        case mgfx::Event::Type::PenAxis: return "PenAxis";
        case mgfx::Event::Type::JoystickAxisMotion: return "JoystickAxisMotion";
        case mgfx::Event::Type::JoystickBallMotion: return "JoystickBallMotion";
        case mgfx::Event::Type::JoystickHatMotion: return "JoystickHatMotion";
        case mgfx::Event::Type::JoystickButtonDown: return "JoystickButtonDown";
        case mgfx::Event::Type::JoystickButtonUp: return "JoystickButtonUp";
        case mgfx::Event::Type::JoystickAdded: return "JoystickAdded";
        case mgfx::Event::Type::JoystickRemoved: return "JoystickRemoved";
        case mgfx::Event::Type::JoystickBatteryUpdated: return "JoystickBatteryUpdated";
        case mgfx::Event::Type::GamepadAxisMotion: return "GamepadAxisMotion";
        case mgfx::Event::Type::GamepadButtonDown: return "GamepadButtonDown";
        case mgfx::Event::Type::GamepadButtonUp: return "GamepadButtonUp";
        case mgfx::Event::Type::GamepadAdded: return "GamepadAdded";
        case mgfx::Event::Type::GamepadRemoved: return "GamepadRemoved";
        case mgfx::Event::Type::GamepadRemapped: return "GamepadRemapped";
        case mgfx::Event::Type::GamepadTouchpadDown: return "GamepadTouchpadDown";
        case mgfx::Event::Type::GamepadTouchpadMotion: return "GamepadTouchpadMotion";
        case mgfx::Event::Type::GamepadTouchpadUp: return "GamepadTouchpadUp";
        case mgfx::Event::Type::GamepadSensorUpdate: return "GamepadSensorUpdate";
        case mgfx::Event::Type::AudioDeviceAdded: return "AudioDeviceAdded";
        case mgfx::Event::Type::AudioDeviceRemoved: return "AudioDeviceRemoved";
        case mgfx::Event::Type::AudioDeviceFormatChanged: return "AudioDeviceFormatChanged";
        case mgfx::Event::Type::DropFile: return "DropFile";
        case mgfx::Event::Type::DropText: return "DropText";
        case mgfx::Event::Type::DropBegin: return "DropBegin";
        case mgfx::Event::Type::DropComplete: return "DropComplete";
        case mgfx::Event::Type::DropPosition: return "DropPosition";
        case mgfx::Event::Type::ClipboardUpdate: return "ClipboardUpdate";
        case mgfx::Event::Type::RenderTargetsReset: return "RenderTargetsReset";
        case mgfx::Event::Type::RenderDeviceReset: return "RenderDeviceReset";
        case mgfx::Event::Type::RenderDeviceLost: return "RenderDeviceLost";
    }
    return "Unknown";
}

std::string EventViewer::formatEvent(const mgfx::Event& event) {
    const char* name = eventTypeName(event.type);
    char buf[512];

    switch (event.type) {
        case mgfx::Event::Type::WindowMoved:
        case mgfx::Event::Type::WindowResized:
            snprintf(buf, sizeof(buf), "[%s] window=%u data=(%d, %d)", name, event.windowID, event.window.data1, event.window.data2);
            break;
        case mgfx::Event::Type::KeyDown:
        case mgfx::Event::Type::KeyUp:
            snprintf(buf, sizeof(buf), "[%s] keycode=%d scancode=%u mod=0x%04x repeat=%d",
                   name, event.key.keycode, event.key.scancode,
                   static_cast<uint16_t>(event.key.mod), event.key.repeat);
            break;
        case mgfx::Event::Type::TextInput:
            snprintf(buf, sizeof(buf), "[%s] text=\"%s\"", name, event.text.text ? event.text.text : "");
            break;
        case mgfx::Event::Type::MouseMotion:
            snprintf(buf, sizeof(buf), "[%s] pos=(%.1f, %.1f) rel=(%.1f, %.1f)",
                   name, event.motion.x, event.motion.y, event.motion.xrel, event.motion.yrel);
            break;
        case mgfx::Event::Type::MouseButtonDown:
        case mgfx::Event::Type::MouseButtonUp:
            snprintf(buf, sizeof(buf), "[%s] button=%u clicks=%u pos=(%.1f, %.1f)",
                   name, event.button.button, event.button.clicks, event.button.x, event.button.y);
            break;
        case mgfx::Event::Type::MouseWheel:
            snprintf(buf, sizeof(buf), "[%s] scroll=(%.2f, %.2f)", name, event.wheel.x, event.wheel.y);
            break;
        default:
            snprintf(buf, sizeof(buf), "[%s]", name);
            break;
    }
    return std::string(buf);
}

void EventViewer::logEvent(const mgfx::Event& event) {
    std::string formatted = formatEvent(event);
    printf("%s\n", formatted.c_str());

    eventLog_.push_back(formatted);
    if (eventLog_.size() > kMaxLogEntries) {
        eventLog_.erase(eventLog_.begin());
    }
}

void EventViewer::onImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGui::Begin("Event Viewer");

    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::Separator();

    ImGui::Text("Recent Events (%zu):", eventLog_.size());
    if (ImGui::Button("Clear")) {
        eventLog_.clear();
    }

    ImGui::BeginChild("EventLog", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (auto it = eventLog_.rbegin(); it != eventLog_.rend(); ++it) {
        ImGui::TextUnformatted(it->c_str());
    }
    ImGui::EndChild();

    ImGui::End();
#endif
}
