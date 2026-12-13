#pragma once

#include <mgfx/mgfx_events.h>
#include <SDL3/SDL_keycode.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

// 2D view controls for pan and zoom manipulation
// Supports:
// - Left mouse drag: pan
// - Scroll wheel: zoom in/out
// - Arrow keys: pan (Shift+arrows for faster pan)
// - +/- keys: zoom in/out
class ViewControls2D {
public:
    ViewControls2D() = default;

    // Set the pan offset (in NDC space)
    void setPan(const glm::vec2& pan) { pan_ = pan; }
    glm::vec2 pan() const { return pan_; }

    // Set zoom level (1.0 = default, >1 = zoomed in)
    void setZoom(float zoom) { zoom_ = std::clamp(zoom, minZoom_, maxZoom_); }
    float zoom() const { return zoom_; }

    // Set zoom limits
    void setZoomLimits(float minZoom, float maxZoom) {
        minZoom_ = minZoom;
        maxZoom_ = maxZoom;
        zoom_ = std::clamp(zoom_, minZoom_, maxZoom_);
    }

    // Sensitivity settings
    void setPanSensitivity(float sensitivity) { panSensitivity_ = sensitivity; }
    void setZoomSensitivity(float sensitivity) { zoomSensitivity_ = sensitivity; }

    // Reset to default view
    void reset() {
        pan_ = glm::vec2(0.0f);
        zoom_ = 1.0f;
    }

    // Process input event, returns true if the event was handled
    bool onEvent(const mgfx::Event& event, float /*viewportWidth*/, float /*viewportHeight*/) {
        switch (event.type) {
            case mgfx::Event::Type::MouseWheel: {
                // Zoom on center
                float zoomFactor = 1.0f + event.wheel.y * zoomSensitivity_ * 0.1f;
                zoom_ = std::clamp(zoom_ * zoomFactor, minZoom_, maxZoom_);
                return true;
            }

            case mgfx::Event::Type::KeyDown: {
                auto keycode = static_cast<uint32_t>(event.key.keycode);
                bool shift = !!(event.key.mod & mgfx::KeyMod::Shift);
                float panAmount = shift ? fastPanSpeed_ : keyboardPanSpeed_;

                // Arrow keys: pan (positive offset shifts UV negative, showing more of left/top)
                if (keycode == SDLK_LEFT) {
                    pan_.x -= panAmount;
                    return true;
                } else if (keycode == SDLK_RIGHT) {
                    pan_.x += panAmount;
                    return true;
                } else if (keycode == SDLK_UP) {
                    pan_.y -= panAmount;
                    return true;
                } else if (keycode == SDLK_DOWN) {
                    pan_.y += panAmount;
                    return true;
                }

                // +/- keys: zoom
                if (keycode == SDLK_EQUALS || keycode == SDLK_PLUS || keycode == SDLK_KP_PLUS) {
                    zoom_ = std::clamp(zoom_ * (1.0f + keyboardZoomSpeed_), minZoom_, maxZoom_);
                    return true;
                } else if (keycode == SDLK_MINUS || keycode == SDLK_KP_MINUS) {
                    zoom_ = std::clamp(zoom_ * (1.0f - keyboardZoomSpeed_), minZoom_, maxZoom_);
                    return true;
                }

                // Home key: reset view
                if (keycode == SDLK_HOME) {
                    reset();
                    return true;
                }
                break;
            }

            default:
                break;
        }
        return false;
    }

    // Get the transform matrix (applies pan then zoom)
    // This transforms NDC coordinates: newPos = zoom * (pos + pan)
    glm::mat3 getTransformMatrix() const {
        glm::mat3 transform(1.0f);
        // Scale
        transform[0][0] = zoom_;
        transform[1][1] = zoom_;
        // Translate
        transform[2][0] = pan_.x;
        transform[2][1] = pan_.y;
        return transform;
    }

    // Get individual components for shader uniforms
    glm::vec2 getOffset() const { return pan_; }
    float getScale() const { return zoom_; }

private:
    // Pan offset in NDC space
    glm::vec2 pan_ = glm::vec2(0.0f);

    // Zoom level
    float zoom_ = 1.0f;

    // Limits
    float minZoom_ = 0.1f;
    float maxZoom_ = 50.0f;

    // Mouse sensitivity
    float panSensitivity_ = 1.0f;
    float zoomSensitivity_ = 1.0f;

    // Keyboard speeds
    float keyboardPanSpeed_ = 0.1f;   // NDC units per key press
    float fastPanSpeed_ = 0.3f;        // Shift+arrow speed
    float keyboardZoomSpeed_ = 0.1f;   // Zoom factor per key press
};
