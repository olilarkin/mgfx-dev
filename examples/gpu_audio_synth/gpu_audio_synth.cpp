#include "gpu_audio_synth.h"
#include <imgui.h>
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkFont.h"
#include "include/core/SkRRect.h"
#include <cmath>
#include <algorithm>

namespace mgfx {

// Visual constants
static constexpr float kStringMarginX = 80.0f;       // Left/right margin for labels
static constexpr float kChordBarHeight = 50.0f;      // Height of chord bar area
static constexpr float kChordBarMargin = 10.0f;      // Margin around chord bars
static constexpr float kStringMarginTop = 70.0f;     // Top margin (includes chord bars)
static constexpr float kStringMarginBottom = 30.0f;  // Bottom margin
static constexpr float kStringHitRadius = 15.0f;     // Click detection radius (smaller for more strings)
static constexpr float kMaxDragDisplacement = 30.0f;

// String colors - gradient from bass (warm) to treble (bright)
static uint32_t getStringColor(int index, int total) {
    float t = static_cast<float>(index) / static_cast<float>(total - 1);
    // Interpolate from warm brass to bright silver
    int r = static_cast<int>(212 - t * 60);
    int g = static_cast<int>(165 - t * 40);
    int b = static_cast<int>(116 + t * 80);
    return 0xFF000000 | (r << 16) | (g << 8) | b;
}

// String thickness - thicker for bass, thinner for treble
static float getStringThickness(int index, int total) {
    float t = static_cast<float>(index) / static_cast<float>(total - 1);
    return 3.5f - t * 2.0f;  // 3.5 to 1.5
}

// Chord bar colors
static const uint32_t kChordColors[] = {
    0xFF4A7C59,  // C - green
    0xFF7C594A,  // Dm - brown
    0xFF594A7C,  // Em - purple
    0xFF7C6B4A,  // F - olive
    0xFF4A5C7C,  // G - blue
    0xFF7C4A5C,  // Am - mauve
    0xFF5C7C4A,  // G7 - lime
};

GPUAudioSynthDemo::GPUAudioSynthDemo(Context& ctx, Window* window)
    : window_(window)
    , audioGen_(std::make_unique<AudioGenerator>())
    , synth_(std::make_unique<GPUSynthesizer>(ctx))
{
    // Initialize string info from synthesizer
    for (int i = 0; i < kNumStrings; ++i) {
        strings_[i].noteName = GPUSynthesizer::kStringNotes[i];
        strings_[i].frequency = GPUSynthesizer::kStringFrequencies[i];
        strings_[i].inChord = true;
    }

    // Initialize chords
    initChords();
    selectChord(0);  // Start with C major
}

GPUAudioSynthDemo::~GPUAudioSynthDemo() = default;

void GPUAudioSynthDemo::initChords() {
    // Define chords based on diatonic scale indices:
    // 0=C3, 1=D3, 2=E3, 3=F3, 4=G3, 5=A3, 6=B3
    // 7=C4, 8=D4, 9=E4, 10=F4, 11=G4, 12=A4, 13=B4, 14=C5

    // C major: C E G (indices 0,2,4 and 7,9,11 and 14)
    chords_.push_back({"C", {0, 2, 4, 7, 9, 11, 14}});

    // D minor: D F A (indices 1,3,5 and 8,10,12)
    chords_.push_back({"Dm", {1, 3, 5, 8, 10, 12}});

    // E minor: E G B (indices 2,4,6 and 9,11,13)
    chords_.push_back({"Em", {2, 4, 6, 9, 11, 13}});

    // F major: F A C (indices 3,5,0,7 and 10,12,14)
    chords_.push_back({"F", {0, 3, 5, 7, 10, 12, 14}});

    // G major: G B D (indices 4,6,1,8 and 11,13)
    chords_.push_back({"G", {1, 4, 6, 8, 11, 13}});

    // A minor: A C E (indices 5,0,2,7,9 and 12,14)
    chords_.push_back({"Am", {0, 2, 5, 7, 9, 12, 14}});

    // G7: G B D F (indices 4,6,1,3,8 and 10,11,13)
    chords_.push_back({"G7", {1, 3, 4, 6, 8, 10, 11, 13}});
}

void GPUAudioSynthDemo::selectChord(int index) {
    if (index < 0 || index >= static_cast<int>(chords_.size())) return;

    selectedChord_ = index;

    // Update which strings are in the chord
    for (int i = 0; i < kNumStrings; ++i) {
        strings_[i].inChord = false;
    }

    for (int stringIdx : chords_[index].activeStrings) {
        if (stringIdx >= 0 && stringIdx < kNumStrings) {
            strings_[stringIdx].inChord = true;
        }
    }
}

bool GPUAudioSynthDemo::isStringInChord(int stringIndex) const {
    if (stringIndex < 0 || stringIndex >= kNumStrings) return false;
    return strings_[stringIndex].inChord;
}

void GPUAudioSynthDemo::update(float deltaTime) {
    animationTime_ += deltaTime;

    // Generate audio if we have space in the buffer
    generateAudio();
}

void GPUAudioSynthDemo::generateAudio() {
    if (!audioGen_ || !synth_ || !audioGen_->isValid() || !synth_->isValid()) {
        return;
    }

    // Keep the audio buffer reasonably full
    constexpr size_t kTargetBufferedFrames = 2205;  // ~50ms at 44100Hz

    while (audioGen_->bufferFreeSpace() >= GPUSynthesizer::kBufferSize &&
           audioGen_->bufferedFrames() < kTargetBufferedFrames) {
        const float* samples = synth_->synthesize();
        audioGen_->pushSamples(samples, GPUSynthesizer::kBufferSize);
    }
}

void GPUAudioSynthDemo::render(SkCanvas* canvas, int width, int height) {
    float w = static_cast<float>(width);
    float h = static_cast<float>(height);

    // Calculate layout
    float stringLeft = kStringMarginX;
    float stringRight = w - kStringMarginX;

    // Chord bars at top
    float chordBarY = kChordBarMargin;

    // Strings below chord bars
    float stringsTop = kStringMarginTop;
    float stringsBottom = h - kStringMarginBottom;
    float availableHeight = stringsBottom - stringsTop;
    float stringSpacing = availableHeight / static_cast<float>(kNumStrings - 1);

    // Update string Y positions
    for (int i = 0; i < kNumStrings; ++i) {
        strings_[i].y = stringsTop + static_cast<float>(i) * stringSpacing;
        strings_[i].restY = strings_[i].y;
    }

    // Cache layout for mouse handlers
    layoutScale_ = window_ ? window_->displayScale() : 1.0f;
    layoutLeft_ = stringLeft;
    layoutRight_ = stringRight;
    chordBarTop_ = chordBarY;
    chordBarBottom_ = chordBarY + kChordBarHeight;

    // Clear background - dark wood color
    canvas->clear(SkColorSetRGB(35, 28, 24));

    // Draw chord bars
    drawChordBars(canvas, chordBarY, kChordBarHeight);

    // Draw each string
    for (int i = 0; i < kNumStrings; ++i) {
        drawString(canvas, i, stringLeft, stringRight);

        // Draw note label on left
        drawStringLabel(canvas, i, 8, strings_[i].y);
    }

    // Draw frequency labels on right (only for some strings to avoid clutter)
    SkPaint freqPaint;
    freqPaint.setColor(SkColorSetRGB(100, 100, 100));
    freqPaint.setAntiAlias(true);
    SkFont freqFont;
    freqFont.setSize(10);
    for (int i = 0; i < kNumStrings; i += 7) {  // Every octave
        char freqText[32];
        snprintf(freqText, sizeof(freqText), "%.0f Hz", strings_[i].frequency);
        canvas->drawString(freqText, stringRight + 8, strings_[i].y + 4, freqFont, freqPaint);
    }

    // Draw instruction text
    SkPaint textPaint;
    textPaint.setColor(SkColorSetARGB(180, 255, 255, 255));
    textPaint.setAntiAlias(true);
    SkFont textFont;
    textFont.setSize(12);
    canvas->drawString("Click chord bar, then strum strings", w / 2 - 120, h - 8, textFont, textPaint);
}

void GPUAudioSynthDemo::drawChordBars(SkCanvas* canvas, float top, float height) {
    float totalWidth = layoutRight_ - layoutLeft_;
    float barWidth = (totalWidth - kChordBarMargin * (chords_.size() - 1)) / chords_.size();

    chordBarLayout_.clear();

    SkFont font;
    font.setSize(16);

    for (size_t i = 0; i < chords_.size(); ++i) {
        float x = layoutLeft_ + i * (barWidth + kChordBarMargin);

        ChordBarInfo info = {x, top, barWidth, height};
        chordBarLayout_.push_back(info);

        // Determine bar state
        bool isSelected = (static_cast<int>(i) == selectedChord_);
        bool isHovered = (static_cast<int>(i) == hoveredChord_);
        bool isPressed = (static_cast<int>(i) == pressedChord_);

        // Bar color
        uint32_t baseColor = kChordColors[i % 7];
        uint32_t color = baseColor;

        if (isPressed) {
            // Darken when pressed
            int r = ((baseColor >> 16) & 0xFF) * 3 / 4;
            int g = ((baseColor >> 8) & 0xFF) * 3 / 4;
            int b = (baseColor & 0xFF) * 3 / 4;
            color = 0xFF000000 | (r << 16) | (g << 8) | b;
        } else if (isHovered) {
            // Lighten when hovered
            int r = std::min(255, static_cast<int>(((baseColor >> 16) & 0xFF) + 30));
            int g = std::min(255, static_cast<int>(((baseColor >> 8) & 0xFF) + 30));
            int b = std::min(255, static_cast<int>((baseColor & 0xFF) + 30));
            color = 0xFF000000 | (r << 16) | (g << 8) | b;
        }

        // Draw bar background
        SkPaint barPaint;
        barPaint.setColor(color);
        barPaint.setAntiAlias(true);

        SkRRect rrect = SkRRect::MakeRectXY(SkRect::MakeXYWH(x, top, barWidth, height), 6, 6);
        canvas->drawRRect(rrect, barPaint);

        // Draw selection indicator
        if (isSelected) {
            SkPaint borderPaint;
            borderPaint.setColor(SK_ColorWHITE);
            borderPaint.setAntiAlias(true);
            borderPaint.setStyle(SkPaint::kStroke_Style);
            borderPaint.setStrokeWidth(3);
            canvas->drawRRect(rrect, borderPaint);
        }

        // Draw chord name
        SkPaint textPaint;
        textPaint.setColor(SK_ColorWHITE);
        textPaint.setAntiAlias(true);

        const std::string& name = chords_[i].name;
        float textX = x + barWidth / 2 - (name.length() * 5);  // Rough centering
        float textY = top + height / 2 + 6;
        canvas->drawString(name.c_str(), textX, textY, font, textPaint);
    }
}

void GPUAudioSynthDemo::drawString(SkCanvas* canvas, int index, float stringLeft, float stringRight) {
    const StringAnimation& anim = stringAnimations_[index];
    bool inChord = strings_[index].inChord;

    // Muted strings are dimmer
    float alpha = inChord ? 1.0f : 0.3f;

    uint32_t baseColor = getStringColor(index, kNumStrings);
    int r = static_cast<int>(((baseColor >> 16) & 0xFF) * alpha);
    int g = static_cast<int>(((baseColor >> 8) & 0xFF) * alpha);
    int b = static_cast<int>((baseColor & 0xFF) * alpha);
    uint32_t color = 0xFF000000 | (r << 16) | (g << 8) | b;

    SkPaint paint;
    paint.setColor(color);
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(getStringThickness(index, kNumStrings));

    // Number of segments for smooth curve
    constexpr int kSegments = 60;

    float baseY = strings_[index].y;

    // If dragging this string, add displacement
    float dragDisplacement = 0.0f;
    if (dragging_ && dragStringIndex_ == index) {
        dragDisplacement = dragAmplitude_ * kMaxDragDisplacement;
    }

    // Build path for string
    SkPathBuilder pathBuilder;
    SkPathBuilder shadowBuilder;

    for (int seg = 0; seg <= kSegments; ++seg) {
        float t = static_cast<float>(seg) / static_cast<float>(kSegments);
        float x = stringLeft + t * (stringRight - stringLeft);

        // Calculate displacement
        float displacement = 0.0f;

        // Add animated vibration
        if (anim.active) {
            float elapsed = animationTime_ - anim.startTime;
            displacement = computeStringDisplacement(index, t, elapsed);
        }

        // Add drag displacement
        if (dragDisplacement != 0.0f) {
            float dragT = dragX_;
            float dist = std::abs(t - dragT);
            float influence = std::max(0.0f, 1.0f - dist / std::max(dragT, 1.0f - dragT));
            displacement += dragDisplacement * influence;
        }

        float y = baseY + displacement;

        if (seg == 0) {
            pathBuilder.moveTo(x, y);
            shadowBuilder.moveTo(x + 1, y + 1);
        } else {
            pathBuilder.lineTo(x, y);
            shadowBuilder.lineTo(x + 1, y + 1);
        }
    }

    SkPath path = pathBuilder.detach();
    SkPath shadowPath = shadowBuilder.detach();

    // Draw shadow
    if (inChord) {
        SkPaint shadowPaint;
        shadowPaint.setColor(SkColorSetARGB(40, 0, 0, 0));
        shadowPaint.setAntiAlias(true);
        shadowPaint.setStyle(SkPaint::kStroke_Style);
        shadowPaint.setStrokeWidth(getStringThickness(index, kNumStrings) + 2);
        canvas->drawPath(shadowPath, shadowPaint);
    }

    // Draw string
    canvas->drawPath(path, paint);
}

void GPUAudioSynthDemo::drawStringLabel(SkCanvas* canvas, int index, float x, float y) {
    bool inChord = strings_[index].inChord;

    SkPaint textPaint;
    textPaint.setColor(inChord ? SK_ColorWHITE : SkColorSetARGB(100, 255, 255, 255));
    textPaint.setAntiAlias(true);

    SkFont font;
    font.setSize(11);

    canvas->drawString(strings_[index].noteName.c_str(), x, y + 4, font, textPaint);
}

float GPUAudioSynthDemo::getStringY(int index) const {
    return strings_[index].y;
}

int GPUAudioSynthDemo::hitTestString(float x, float y, float stringLeft, float stringRight) const {
    // Check if x is within string bounds
    if (x < stringLeft - kStringHitRadius || x > stringRight + kStringHitRadius) {
        return -1;
    }

    // Find closest string
    int closestString = -1;
    float closestDist = kStringHitRadius;

    for (int i = 0; i < kNumStrings; ++i) {
        float dist = std::abs(y - strings_[i].y);
        if (dist < closestDist) {
            closestDist = dist;
            closestString = i;
        }
    }

    return closestString;
}

int GPUAudioSynthDemo::hitTestChordBar(float x, float y) const {
    for (size_t i = 0; i < chordBarLayout_.size(); ++i) {
        const ChordBarInfo& bar = chordBarLayout_[i];
        if (x >= bar.x && x <= bar.x + bar.width &&
            y >= bar.y && y <= bar.y + bar.height) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

float GPUAudioSynthDemo::computeStringDisplacement(int stringIndex, float normalizedX, float time) const {
    const StringAnimation& anim = stringAnimations_[stringIndex];
    if (!anim.active || anim.amplitude < 0.001f) {
        return 0.0f;
    }

    // Sum of harmonic modes for standing wave
    float displacement = 0.0f;
    constexpr float kPi = 3.14159265358979f;
    float baseDecay = 2.0f + (synth_ ? synth_->damping() : 0.0f);

    // Sum first 6 harmonics for visualization
    for (int n = 1; n <= 6; ++n) {
        float modeShape = std::sin(static_cast<float>(n) * kPi * normalizedX);
        float pluckAmp = std::sin(static_cast<float>(n) * kPi * anim.pluckPosition);
        pluckAmp = std::abs(pluckAmp) / static_cast<float>(n);

        float omega = 2.0f * kPi * anim.frequency * static_cast<float>(n);
        float timeOsc = std::cos(omega * time);

        float decay = baseDecay + static_cast<float>(n) * 0.5f;
        float envelope = std::exp(-decay * time);

        displacement += anim.amplitude * pluckAmp * modeShape * timeOsc * envelope;
    }

    return displacement * kMaxDragDisplacement;
}

void GPUAudioSynthDemo::onMouseDown(float x, float y) {
    if (!window_) return;

    float scale = layoutScale_;
    float sx = x * scale;
    float sy = y * scale;

    // Check if clicking on a chord bar
    int chordIndex = hitTestChordBar(sx, sy);
    if (chordIndex >= 0) {
        pressedChord_ = chordIndex;
        selectChord(chordIndex);
        return;
    }

    // Check if clicking in string area
    if (sx >= layoutLeft_ && sx <= layoutRight_ && sy > chordBarBottom_) {
        dragging_ = true;
        dragStringIndex_ = -1;
        lastMouseX_ = sx;
        lastMouseY_ = sy;
        strummedStrings_.fill(false);

        // Check if started on a string
        int stringIndex = hitTestString(sx, sy, layoutLeft_, layoutRight_);
        if (stringIndex >= 0) {
            dragStringIndex_ = stringIndex;
            dragStartY_ = sy;
            dragX_ = (sx - layoutLeft_) / (layoutRight_ - layoutLeft_);
            dragX_ = std::clamp(dragX_, 0.05f, 0.95f);
            dragAmplitude_ = 0.0f;
        }
    }
}

void GPUAudioSynthDemo::onMouseMove(float x, float y) {
    float scale = layoutScale_;
    float sx = x * scale;
    float sy = y * scale;

    // Update hover state for chord bars
    hoveredChord_ = hitTestChordBar(sx, sy);

    if (!dragging_) return;

    // Check for string crossings (strumming)
    for (int i = 0; i < kNumStrings; ++i) {
        if (strummedStrings_[i]) continue;
        if (i == dragStringIndex_) continue;

        // Only strum strings that are in the current chord
        if (!strings_[i].inChord) continue;

        float stringY = strings_[i].y;

        bool crossedDown = (lastMouseY_ < stringY && sy >= stringY);
        bool crossedUp = (lastMouseY_ > stringY && sy <= stringY);

        if (crossedDown || crossedUp) {
            float pluckX = (sx - layoutLeft_) / (layoutRight_ - layoutLeft_);
            pluckX = std::clamp(pluckX, 0.05f, 0.95f);

            float velocity = std::abs(sy - lastMouseY_);
            float amp = std::clamp(velocity / 30.0f, 0.4f, 1.0f);

            if (synth_) {
                synth_->pluck(i, pluckX, amp);
            }

            StringAnimation& anim = stringAnimations_[i];
            anim.active = true;
            anim.startTime = animationTime_;
            anim.pluckPosition = pluckX;
            anim.amplitude = amp;
            anim.frequency = strings_[i].frequency;

            strummedStrings_[i] = true;
        }
    }

    // Update drag state for single-string plucking
    if (dragStringIndex_ >= 0) {
        float displacement = sy - strings_[dragStringIndex_].y;
        dragAmplitude_ = std::clamp(displacement / kMaxDragDisplacement, -1.0f, 1.0f);
        dragX_ = (sx - layoutLeft_) / (layoutRight_ - layoutLeft_);
        dragX_ = std::clamp(dragX_, 0.05f, 0.95f);
    }

    lastMouseX_ = sx;
    lastMouseY_ = sy;
}

void GPUAudioSynthDemo::onMouseUp(float /*x*/, float /*y*/) {
    pressedChord_ = -1;

    if (!dragging_) return;

    // If dragging a single string (in chord), pluck on release
    if (dragStringIndex_ >= 0 && !strummedStrings_[dragStringIndex_] && strings_[dragStringIndex_].inChord) {
        float absAmp = std::abs(dragAmplitude_);
        if (absAmp > 0.1f && synth_) {
            synth_->pluck(dragStringIndex_, dragX_, absAmp);

            StringAnimation& anim = stringAnimations_[dragStringIndex_];
            anim.active = true;
            anim.startTime = animationTime_;
            anim.pluckPosition = dragX_;
            anim.amplitude = absAmp;
            anim.frequency = strings_[dragStringIndex_].frequency;
        }
    }

    dragging_ = false;
    dragStringIndex_ = -1;
    dragAmplitude_ = 0.0f;
    strummedStrings_.fill(false);
}

void GPUAudioSynthDemo::renderImGui() {
    ImGui::Begin("GPU Autoharp");

    // Chord selection
    ImGui::Text("Chords");
    for (size_t i = 0; i < chords_.size(); ++i) {
        if (i > 0) ImGui::SameLine();
        bool isSelected = (static_cast<int>(i) == selectedChord_);
        if (isSelected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.3f, 0.5f, 0.3f, 1.0f));
        }
        if (ImGui::Button(chords_[i].name.c_str())) {
            selectChord(static_cast<int>(i));
        }
        if (isSelected) {
            ImGui::PopStyleColor();
        }
    }

    ImGui::Separator();

    // Volume control
    float vol = volume();
    if (ImGui::SliderFloat("Volume", &vol, 0.0f, 1.0f)) {
        setVolume(vol);
    }

    // Damping control
    float damp = damping();
    if (ImGui::SliderFloat("Damping", &damp, 0.0f, 10.0f)) {
        setDamping(damp);
    }

    ImGui::Separator();
    ImGui::Text("Performance");

    ImGui::Text("GPU Compute: %.2f ms", gpuComputeTimeMs());
    ImGui::Text("Audio Buffer: %.0f%%", audioBufferUsage() * 100.0f);
    ImGui::Text("Audio Underruns: %llu", static_cast<unsigned long long>(audioUnderruns()));

    if (synth_) {
        const auto& voices = synth_->voices();
        int activeCount = 0;
        for (const auto& voice : voices) {
            if (voice.active) activeCount++;
        }
        ImGui::Text("Voices: %d / %d", activeCount, GPUSynthesizer::kMaxVoices);
    }

    ImGui::End();
}

void GPUAudioSynthDemo::setVolume(float vol) {
    if (audioGen_) {
        audioGen_->setVolume(std::clamp(vol, 0.0f, 1.0f));
    }
}

float GPUAudioSynthDemo::volume() const {
    return audioGen_ ? audioGen_->volume() : 1.0f;
}

void GPUAudioSynthDemo::setDamping(float damping) {
    if (synth_) {
        synth_->setDamping(std::clamp(damping, 0.0f, 20.0f));
    }
}

float GPUAudioSynthDemo::damping() const {
    return synth_ ? synth_->damping() : 0.0f;
}

float GPUAudioSynthDemo::gpuComputeTimeMs() const {
    return synth_ ? synth_->lastComputeTimeMs() : 0.0f;
}

float GPUAudioSynthDemo::audioBufferUsage() const {
    if (!audioGen_) return 0.0f;
    return static_cast<float>(audioGen_->bufferedFrames()) /
           static_cast<float>(AudioGenerator::kBufferCapacity);
}

uint64_t GPUAudioSynthDemo::audioUnderruns() const {
    return audioGen_ ? audioGen_->underruns() : 0;
}

} // namespace mgfx
