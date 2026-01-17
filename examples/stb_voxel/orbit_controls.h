#pragma once

#include "mgfx_events.h"
#include <SDL3/SDL_keycode.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

// Orbit controls for 3D camera manipulation
// Supports:
// - Left mouse drag: rotate around target
// - Scroll wheel: zoom in/out
// - Right mouse drag: pan
// - Arrow keys: rotate (Shift+arrows for pan)
// - +/- keys: zoom in/out
class OrbitControls {
public:
    OrbitControls() = default;

    // Set the target point to orbit around
    void setTarget(const glm::vec3& target) { target_ = target; }
    glm::vec3 target() const { return target_; }

    // Set distance from target
    void setDistance(float distance) { distance_ = std::clamp(distance, minDistance_, maxDistance_); }
    float distance() const { return distance_; }

    // Set rotation angles (in radians)
    void setYaw(float yaw) { yaw_ = yaw; }
    void setPitch(float pitch) { pitch_ = std::clamp(pitch, minPitch_, maxPitch_); }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }

    // Set distance limits
    void setDistanceLimits(float minDist, float maxDist) {
        minDistance_ = minDist;
        maxDistance_ = maxDist;
        distance_ = std::clamp(distance_, minDistance_, maxDistance_);
    }

    // Set pitch limits (in radians)
    void setPitchLimits(float minPitch, float maxPitch) {
        minPitch_ = minPitch;
        maxPitch_ = maxPitch;
        pitch_ = std::clamp(pitch_, minPitch_, maxPitch_);
    }

    // Sensitivity settings
    void setRotateSensitivity(float sensitivity) { rotateSensitivity_ = sensitivity; }
    void setZoomSensitivity(float sensitivity) { zoomSensitivity_ = sensitivity; }
    void setPanSensitivity(float sensitivity) { panSensitivity_ = sensitivity; }

    // Process input event, returns true if the event was handled
    bool onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1) { // Left button
                    rotating_ = true;
                    return true;
                } else if (event.button.button == 3) { // Right button
                    panning_ = true;
                    return true;
                }
                break;

            case mgfx::Event::Type::MouseButtonUp:
                if (event.button.button == 1) {
                    rotating_ = false;
                    return true;
                } else if (event.button.button == 3) {
                    panning_ = false;
                    return true;
                }
                break;

            case mgfx::Event::Type::MouseMotion:
                if (rotating_) {
                    yaw_ -= event.motion.xrel * rotateSensitivity_;
                    pitch_ -= event.motion.yrel * rotateSensitivity_;
                    pitch_ = std::clamp(pitch_, minPitch_, maxPitch_);
                    return true;
                } else if (panning_) {
                    // Pan in camera-local coordinates
                    glm::vec3 right = glm::normalize(glm::cross(getDirection(), up_));
                    glm::vec3 up = glm::normalize(glm::cross(right, getDirection()));
                    target_ += right * event.motion.xrel * panSensitivity_ * distance_ * 0.001f;
                    target_ -= up * event.motion.yrel * panSensitivity_ * distance_ * 0.001f;
                    return true;
                }
                break;

            case mgfx::Event::Type::MouseWheel:
                distance_ -= event.wheel.y * zoomSensitivity_ * distance_ * 0.1f;
                distance_ = std::clamp(distance_, minDistance_, maxDistance_);
                return true;

            case mgfx::Event::Type::KeyDown: {
                auto keycode = static_cast<uint32_t>(event.key.keycode);
                bool shift = !!(event.key.mod & mgfx::KeyMod::Shift);

                if (shift) {
                    // Shift + arrows: pan
                    glm::vec3 right = glm::normalize(glm::cross(getDirection(), up_));
                    glm::vec3 up = glm::normalize(glm::cross(right, getDirection()));
                    float panAmount = distance_ * keyboardPanSpeed_;

                    if (keycode == SDLK_LEFT) {
                        target_ -= right * panAmount;
                        return true;
                    } else if (keycode == SDLK_RIGHT) {
                        target_ += right * panAmount;
                        return true;
                    } else if (keycode == SDLK_UP) {
                        target_ += up * panAmount;
                        return true;
                    } else if (keycode == SDLK_DOWN) {
                        target_ -= up * panAmount;
                        return true;
                    }
                } else {
                    // Arrow keys: rotate
                    if (keycode == SDLK_LEFT) {
                        yaw_ += keyboardRotateSpeed_;
                        return true;
                    } else if (keycode == SDLK_RIGHT) {
                        yaw_ -= keyboardRotateSpeed_;
                        return true;
                    } else if (keycode == SDLK_UP) {
                        pitch_ += keyboardRotateSpeed_;
                        pitch_ = std::clamp(pitch_, minPitch_, maxPitch_);
                        return true;
                    } else if (keycode == SDLK_DOWN) {
                        pitch_ -= keyboardRotateSpeed_;
                        pitch_ = std::clamp(pitch_, minPitch_, maxPitch_);
                        return true;
                    }
                }

                // +/- or =/- keys: zoom
                if (keycode == SDLK_EQUALS || keycode == SDLK_PLUS || keycode == SDLK_KP_PLUS) {
                    distance_ -= distance_ * keyboardZoomSpeed_;
                    distance_ = std::clamp(distance_, minDistance_, maxDistance_);
                    return true;
                } else if (keycode == SDLK_MINUS || keycode == SDLK_KP_MINUS) {
                    distance_ += distance_ * keyboardZoomSpeed_;
                    distance_ = std::clamp(distance_, minDistance_, maxDistance_);
                    return true;
                }

                // WASD keys: move target (fly-style movement)
                {
                    glm::vec3 forward = getDirection();
                    forward.y = 0;  // Keep movement horizontal
                    if (glm::length(forward) > 0.001f) forward = glm::normalize(forward);
                    glm::vec3 right = glm::normalize(glm::cross(forward, up_));
                    float moveAmount = distance_ * wasdSpeed_;

                    if (keycode == SDLK_W) {
                        target_ += forward * moveAmount;
                        return true;
                    } else if (keycode == SDLK_S) {
                        target_ -= forward * moveAmount;
                        return true;
                    } else if (keycode == SDLK_A) {
                        target_ -= right * moveAmount;
                        return true;
                    } else if (keycode == SDLK_D) {
                        target_ += right * moveAmount;
                        return true;
                    } else if (keycode == SDLK_Q || keycode == SDLK_SPACE) {
                        target_.y += moveAmount;  // Move up
                        return true;
                    } else if (keycode == SDLK_E || keycode == SDLK_LCTRL) {
                        target_.y -= moveAmount;  // Move down
                        return true;
                    }
                }
                break;
            }

            default:
                break;
        }
        return false;
    }

    // Get the camera position
    glm::vec3 getPosition() const {
        float x = distance_ * std::cos(pitch_) * std::sin(yaw_);
        float y = distance_ * std::sin(pitch_);
        float z = distance_ * std::cos(pitch_) * std::cos(yaw_);
        return target_ + glm::vec3(x, y, z);
    }

    // Get the direction from camera to target
    glm::vec3 getDirection() const {
        return glm::normalize(target_ - getPosition());
    }

    // Get the view matrix
    glm::mat4 getViewMatrix() const {
        return glm::lookAt(getPosition(), target_, up_);
    }

    // Get projection matrix with given aspect ratio
    glm::mat4 getProjectionMatrix(float aspect, float fov = 45.0f, float near = 0.1f, float far = 100.0f) const {
        return glm::perspective(glm::radians(fov), aspect, near, far);
    }

    // Convenience method to get combined view-projection matrix
    glm::mat4 getViewProjectionMatrix(float aspect, float fov = 45.0f, float near = 0.1f, float far = 100.0f) const {
        return getProjectionMatrix(aspect, fov, near, far) * getViewMatrix();
    }

    // Check if currently interacting
    bool isRotating() const { return rotating_; }
    bool isPanning() const { return panning_; }
    bool isInteracting() const { return rotating_ || panning_; }

private:
    // Target point to orbit around
    glm::vec3 target_ = glm::vec3(0.0f);

    // Up vector
    glm::vec3 up_ = glm::vec3(0.0f, 1.0f, 0.0f);

    // Spherical coordinates relative to target
    float distance_ = 5.0f;
    float yaw_ = 0.0f;      // Horizontal angle (radians)
    float pitch_ = 0.3f;    // Vertical angle (radians)

    // Limits
    float minDistance_ = 0.5f;
    float maxDistance_ = 100.0f;
    float minPitch_ = -1.5f;  // ~-85 degrees
    float maxPitch_ = 1.5f;   // ~85 degrees

    // Mouse sensitivity
    float rotateSensitivity_ = 0.005f;
    float zoomSensitivity_ = 1.0f;
    float panSensitivity_ = 1.0f;

    // Keyboard speeds
    float keyboardRotateSpeed_ = 0.05f;  // radians per key press
    float keyboardZoomSpeed_ = 0.1f;     // fraction of distance per key press
    float keyboardPanSpeed_ = 0.1f;      // fraction of distance per key press
    float wasdSpeed_ = 0.15f;            // fraction of distance per key press

    // Interaction state
    bool rotating_ = false;
    bool panning_ = false;
};
