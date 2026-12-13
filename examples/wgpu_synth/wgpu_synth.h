#pragma once

#include <mgfx/mgfx.h>
#include "audio_generator.h"
#include "gpu_synthesizer.h"
#include "synth_settings.h"
#include <memory>
#include <array>
#include <vector>
#include <string>

class SkCanvas;
class SkPaint;
class SkPath;

namespace mgfx {

// Autoharp chord definition
struct Chord {
    std::string name;
    std::vector<int> activeStrings;  // Indices of strings that ring for this chord
};

// GPU Autoharp Demo
// Displays diatonic strings with chord bars
// Synthesizes audio using WebGPU compute shaders
class GPUAudioSynthDemo {
public:
    static constexpr int kNumStrings = 15;  // Diatonic scale + octave

    GPUAudioSynthDemo(Context& ctx, Window* window);
    ~GPUAudioSynthDemo();

    // Non-copyable
    GPUAudioSynthDemo(const GPUAudioSynthDemo&) = delete;
    GPUAudioSynthDemo& operator=(const GPUAudioSynthDemo&) = delete;

    // Update and render
    void update(float deltaTime);
    void render(SkCanvas* canvas, int width, int height);
    void renderImGui();

    // Event handling
    void onMouseDown(float x, float y);
    void onMouseMove(float x, float y);
    void onMouseUp(float x, float y);

    // Settings
    void setVolume(float vol);
    float volume() const;
    void setDamping(float damping);
    float damping() const;

    bool isValid() const { return synth_ && synth_->isValid(); }
    bool audioAvailable() const { return audioGen_ && audioGen_->isValid(); }
    void applySettings(const MGFXSynthSettings& settings);
    MGFXSynthSettings settings() const;
    const std::vector<Chord>& chords() const { return chords_; }
    int activeVoiceCount() const;
    void setSuspended(bool suspended);
    bool suspended() const { return suspended_; }
    // Native hosts render in logical points and forward unscaled pointer input.
    void renderNative(SkCanvas* canvas, int width, int height, bool controlsVisible);
    void nativePointer(int phase, float x, float y);
    void strum();
    void cancelPointer();

    // Stats
    float gpuComputeTimeMs() const;
    float audioBufferUsage() const;
    uint64_t audioUnderruns() const;

private:
    Window* window_;

    std::unique_ptr<AudioGenerator> audioGen_;
    std::unique_ptr<GPUSynthesizer> synth_;
    bool suspended_ = false, nativeRendering_ = false;
    float volume_ = 1.f;
    float nativeFit_ = 1.f;

    // String layout
    struct StringInfo {
        float y;                    // Y position on screen
        float restY;                // Rest Y position
        std::string noteName;       // E.g., "C3", "D3"
        float frequency;            // Frequency in Hz
        bool inChord = true;        // Is this string active in current chord?
    };
    std::array<StringInfo, kNumStrings> strings_;

    // Chord system
    std::vector<Chord> chords_;
    int selectedChord_ = 0;
    void initChords();
    void initChordsForScale(GPUSynthesizer::Scale scale);
    void selectChord(int index);
    bool isStringInChord(int stringIndex) const;
    void updateStringsFromScale();

    // Chord bar layout
    struct ChordBarInfo {
        float x, y, width, height;
    };
    std::vector<ChordBarInfo> chordBarLayout_;
    int hoveredChord_ = -1;
    int pressedChord_ = -1;

    // Interaction state
    bool dragging_ = false;
    int dragStringIndex_ = -1;
    float dragStartY_ = 0.0f;
    float dragX_ = 0.5f;          // Normalized X position (0-1)
    float dragAmplitude_ = 0.0f;

    // Strumming state
    float lastMouseY_ = 0.0f;     // For detecting string crossings
    float lastMouseX_ = 0.0f;
    std::array<bool, kNumStrings> strummedStrings_{};  // Track which strings were strummed this drag

    // Visual animation state (per string)
    struct StringAnimation {
        bool active = false;
        float startTime = 0.0f;
        float pluckPosition = 0.5f;
        float amplitude = 0.0f;
        float frequency = 0.0f;
    };
    std::array<StringAnimation, kNumStrings> stringAnimations_;

    float animationTime_ = 0.0f;

    // Arpeggiator
    enum class ArpPattern {
        Up,
        Down,
        UpDown,
        Random,
        Tremolo,      // Rapid repeat of one note
        Cascade,      // Groups of 3, cascading
        NumPatterns
    };
    static const char* arpPatternName(ArpPattern p);

    enum class ArpDivision {
        Quarter,      // 1/4 notes
        Eighth,       // 1/8 notes
        EighthTriplet,// 1/8 triplets
        Sixteenth,    // 1/16 notes
        SixteenthTriplet, // 1/16 triplets
        ThirtySecond, // 1/32 notes
        NumDivisions
    };
    static const char* arpDivisionName(ArpDivision d);
    static float arpDivisionMultiplier(ArpDivision d);

    bool arpEnabled_ = false;
    ArpPattern arpPattern_ = ArpPattern::Up;
    ArpDivision arpDivision_ = ArpDivision::Eighth;
    float arpTempo_ = 120.0f;        // BPM
    double arpSampleAccum_ = 0.0;    // Accumulated samples (high precision for timing)
    int arpStep_ = 0;                // Current step in pattern
    bool arpDirectionUp_ = true;     // For up-down pattern
    int arpTremoloString_ = -1;      // Current string for tremolo
    std::vector<int> arpActiveStrings_;  // Cached list of active strings

    void updateArpeggiator(float deltaTime);
    void triggerArpNote(uint32_t sampleOffset);
    void rebuildArpActiveStrings();

    // Cached layout (updated each frame, used by mouse handlers)
    float layoutLeft_ = 0.0f;
    float layoutRight_ = 0.0f;
    float layoutScale_ = 1.0f;  // Display scale for high DPI
    float chordBarTop_ = 0.0f;
    float chordBarBottom_ = 0.0f;

    // Audio generation
    void generateAudio();

    // Rendering helpers
    void drawString(SkCanvas* canvas, int index, float stringLeft, float stringRight);
    void drawStringLabel(SkCanvas* canvas, int index, float x, float y);
    void drawChordBars(SkCanvas* canvas, float top, float height);
    float getStringY(int index) const;
    int hitTestString(float x, float y, float stringLeft, float stringRight) const;
    int hitTestChordBar(float x, float y) const;

    // Animation
    float computeStringDisplacement(int stringIndex, float normalizedX, float time) const;
};

} // namespace mgfx
