#pragma once

#include <mgfx/mgfx.h>

#include <string>
#include <vector>

class SkCanvas;

// Preset interpolator example - replicates functionality from Max/MSP int.lib
// Visual and interactive interpolation between parameter presets
class PresetInterpolator {
public:
    explicit PresetInterpolator(mgfx::Context& ctx);
    ~PresetInterpolator();

    // Non-copyable
    PresetInterpolator(const PresetInterpolator&) = delete;
    PresetInterpolator& operator=(const PresetInterpolator&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);

private:
    // Data structures matching original int.lib
    struct Preset {
        float x = 0.0f;            // position X in normalized space
        float y = 0.0f;            // position Y in normalized space
        float radius = 0.1f;       // ball radius (0.025 to 0.2)
        float distance = 0.0f;     // distance from interpolation point
        float coefficient = 0.0f;  // interpolation weight (0-1)
        std::string name;
        bool hidden = false;
    };

    struct Layer {
        std::string name;
        float r = 1.0f, g = 0.5f, b = 0.0f;  // RGB color
        float iposX = 0.0f;                   // interpolation point X
        float iposY = 0.0f;                   // interpolation point Y
        float txtposX = 0.0f;                 // label position X
        float txtposY = 0.0f;                 // label position Y
        std::vector<Preset> presets;
    };

    // Drawing
    void drawBall(SkCanvas* canvas, const Preset& preset, const Layer& layer);
    void drawCrosshair(SkCanvas* canvas, const Layer& layer, bool isActive);
    void drawLines(SkCanvas* canvas, const Layer& layer);
    void drawLabels(SkCanvas* canvas);

    // Calculations
    void calculateDistances(int layerIdx);
    void calculateInterpolation(int layerIdx);
    void calculateAllDistances();
    void calculateAllInterpolation();

    // Hit testing
    int hitTestPreset(float x, float y, int& outLayer);  // returns preset idx, -1 if none

    // Coordinate conversion
    void screenToNormalized(float screenX, float screenY, float& normX, float& normY);
    void normalizedToScreen(float normX, float normY, float& screenX, float& screenY);

    // Sample data initialization
    void initSamplePresets();
    void arrangePresetsInCircle(int layerIdx, float centerX, float centerY,
                                float radius, int count);

    // Member variables
    mgfx::Window* window_ = nullptr;
    std::vector<Layer> layers_;
    int activeLayer_ = 0;

    // Visual options
    bool showLines_ = true;
    bool showFrames_ = false;

    // Drag state
    enum class DragMode { None, Interpolate, MovePreset, ResizePreset };
    DragMode dragMode_ = DragMode::None;
    int dragLayer_ = -1;
    int dragPreset_ = -1;
    float dragStartDistance_ = 0.0f;

    // Window dimensions (cached for coordinate conversion)
    float canvasWidth_ = 800.0f;
    float canvasHeight_ = 600.0f;

    // Zoom state
    float zoom_ = 1.0f;
    float zoomCenterX_ = 0.0f;  // Zoom center in normalized coords
    float zoomCenterY_ = 0.0f;
    static constexpr float kMinZoom = 1.0f;
    static constexpr float kMaxZoom = 5.0f;
    static constexpr float kZoomStep = 0.25f;

    // Constants matching original int.lib
    static constexpr float kCrosshairSize = 0.05f;
    static constexpr float kInnerDotRadius = 0.0125f;
    static constexpr float kMinPresetRadius = 0.025f;
    static constexpr float kMaxPresetRadius = 0.2f;
    static constexpr float kHitTestRadius = 0.1f;

    // Coordinate space: -1.33 to 1.33 (X), -1 to 1 (Y)
    static constexpr float kSpaceMinX = -1.33f;
    static constexpr float kSpaceMaxX = 1.33f;
    static constexpr float kSpaceMinY = -1.0f;
    static constexpr float kSpaceMaxY = 1.0f;
};
