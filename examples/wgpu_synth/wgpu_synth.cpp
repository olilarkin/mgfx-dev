#include "wgpu_synth.h"
#include <mgfx/mgfx_fonts.h>
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkRRect.h"
#include <cmath>
#include <algorithm>
#include <cstdlib>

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
    updateStringsFromScale();

    // Initialize chords for the current scale
    initChords();
    selectChord(0);
}

void GPUAudioSynthDemo::updateStringsFromScale() {
    if (!synth_) return;

    const auto& freqs = synth_->stringFrequencies();
    const auto& notes = synth_->stringNotes();

    for (int i = 0; i < kNumStrings; ++i) {
        strings_[i].noteName = notes[i];
        strings_[i].frequency = freqs[i];
        strings_[i].inChord = true;
    }
}

GPUAudioSynthDemo::~GPUAudioSynthDemo() = default;

void GPUAudioSynthDemo::initChords() {
    if (synth_) {
        initChordsForScale(synth_->scale());
    } else {
        initChordsForScale(GPUSynthesizer::Scale::CMajor);
    }
}

void GPUAudioSynthDemo::initChordsForScale(GPUSynthesizer::Scale scale) {
    chords_.clear();

    // For each scale, define musically appropriate groupings
    // Indices are relative to the 15-string layout (2 octaves)

    switch (scale) {
        case GPUSynthesizer::Scale::CMajor:
            // Western triads
            chords_.push_back({"C", {0, 2, 4, 7, 9, 11, 14}});     // C E G
            chords_.push_back({"Dm", {1, 3, 5, 8, 10, 12}});       // D F A
            chords_.push_back({"Em", {2, 4, 6, 9, 11, 13}});       // E G B
            chords_.push_back({"F", {0, 3, 5, 7, 10, 12, 14}});    // F A C
            chords_.push_back({"G", {1, 4, 6, 8, 11, 13}});        // G B D
            chords_.push_back({"Am", {0, 2, 5, 7, 9, 12, 14}});    // A C E
            chords_.push_back({"G7", {1, 3, 4, 6, 8, 10, 11, 13}});// G B D F
            break;

        case GPUSynthesizer::Scale::Hijaz:
        case GPUSynthesizer::Scale::PhrygianDominant:
            // Middle Eastern - use jins (tetrachords) instead of triads
            // Hijaz jins: root, b2, 3, 4
            chords_.push_back({"Hijaz", {0, 1, 2, 3, 7, 8, 9, 10}});       // Lower tetrachord
            chords_.push_back({"Nahawand", {3, 4, 5, 6, 10, 11, 12, 13}}); // Upper tetrachord
            chords_.push_back({"Ajam", {0, 2, 4, 7, 9, 11, 14}});          // Resolving tones
            chords_.push_back({"Root", {0, 3, 4, 7, 10, 11, 14}});         // Root + 4th + 5th
            chords_.push_back({"All", {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14}}); // Free strum
            break;

        case GPUSynthesizer::Scale::Bayati:
            // Bayati maqam groupings
            chords_.push_back({"Bayati", {0, 1, 2, 3, 7, 8, 9, 10}});      // Bayati jins
            chords_.push_back({"Husayni", {3, 4, 5, 6, 10, 11, 12, 13}});  // Upper jins
            chords_.push_back({"Rast", {0, 2, 4, 7, 9, 11, 14}});          // Bright mode
            chords_.push_back({"Sikah", {2, 3, 4, 5, 9, 10, 11, 12}});     // Starting on 3rd
            chords_.push_back({"All", {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14}});
            break;

        case GPUSynthesizer::Scale::DoubleHarmonic:
            // Byzantine scale groupings
            chords_.push_back({"Tonic", {0, 2, 4, 7, 9, 11, 14}});         // Root triad area
            chords_.push_back({"Hijaz", {0, 1, 2, 3, 7, 8, 9, 10}});       // Characteristic
            chords_.push_back({"Upper", {4, 5, 6, 11, 12, 13}});           // Upper region
            chords_.push_back({"Dim", {1, 3, 5, 8, 10, 12}});              // Diminished feel
            chords_.push_back({"All", {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14}});
            break;

        case GPUSynthesizer::Scale::HungarianMinor:
            // Hungarian minor groupings (two augmented 2nds)
            chords_.push_back({"Tonic", {0, 2, 4, 7, 9, 11, 14}});         // i chord area
            chords_.push_back({"Aug2nd", {2, 3, 4, 9, 10, 11}});           // First aug 2nd
            chords_.push_back({"Upper", {4, 5, 6, 11, 12, 13}});           // Second aug 2nd
            chords_.push_back({"Gypsy", {0, 3, 4, 6, 7, 10, 11, 13}});     // Characteristic
            chords_.push_back({"All", {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14}});
            break;

        default:
            // Default: allow all strings
            chords_.push_back({"All", {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14}});
    }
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

    // Update arpeggiator
    rebuildArpActiveStrings();
}

bool GPUAudioSynthDemo::isStringInChord(int stringIndex) const {
    if (stringIndex < 0 || stringIndex >= kNumStrings) return false;
    return strings_[stringIndex].inChord;
}

const char* GPUAudioSynthDemo::arpPatternName(ArpPattern p) {
    switch (p) {
        case ArpPattern::Up: return "Up";
        case ArpPattern::Down: return "Down";
        case ArpPattern::UpDown: return "Up-Down";
        case ArpPattern::Random: return "Random";
        case ArpPattern::Tremolo: return "Tremolo";
        case ArpPattern::Cascade: return "Cascade";
        default: return "Unknown";
    }
}

const char* GPUAudioSynthDemo::arpDivisionName(ArpDivision d) {
    switch (d) {
        case ArpDivision::Quarter: return "1/4";
        case ArpDivision::Eighth: return "1/8";
        case ArpDivision::EighthTriplet: return "1/8T";
        case ArpDivision::Sixteenth: return "1/16";
        case ArpDivision::SixteenthTriplet: return "1/16T";
        case ArpDivision::ThirtySecond: return "1/32";
        default: return "Unknown";
    }
}

float GPUAudioSynthDemo::arpDivisionMultiplier(ArpDivision d) {
    // Returns notes per beat (quarter note = 1 beat)
    switch (d) {
        case ArpDivision::Quarter: return 1.0f;
        case ArpDivision::Eighth: return 2.0f;
        case ArpDivision::EighthTriplet: return 3.0f;
        case ArpDivision::Sixteenth: return 4.0f;
        case ArpDivision::SixteenthTriplet: return 6.0f;
        case ArpDivision::ThirtySecond: return 8.0f;
        default: return 1.0f;
    }
}

void GPUAudioSynthDemo::rebuildArpActiveStrings() {
    arpActiveStrings_.clear();
    for (int i = 0; i < kNumStrings; ++i) {
        if (strings_[i].inChord) {
            arpActiveStrings_.push_back(i);
        }
    }
    // Reset arp state when chord changes
    arpStep_ = 0;
    arpDirectionUp_ = true;
}

void GPUAudioSynthDemo::updateArpeggiator(float deltaTime) {
    if (!arpEnabled_ || arpActiveStrings_.empty()) return;

    constexpr double kSampleRate = 44100.0;

    // Calculate note interval in samples from tempo and division
    double beatsPerSecond = static_cast<double>(arpTempo_) / 60.0;
    double notesPerBeat = static_cast<double>(arpDivisionMultiplier(arpDivision_));
    double samplesPerNote = kSampleRate / (beatsPerSecond * notesPerBeat);

    // For tremolo pattern, play even faster (2x the selected division)
    if (arpPattern_ == ArpPattern::Tremolo) {
        samplesPerNote *= 0.5;
    }

    // Convert deltaTime to samples
    double deltaSamples = static_cast<double>(deltaTime) * kSampleRate;
    arpSampleAccum_ += deltaSamples;

    // Trigger notes at frame boundaries
    // Note: True sample-accurate timing would require queuing events with timestamps
    // and processing them in the audio callback. For now, frame-accurate (~16ms) is fine.
    while (arpSampleAccum_ >= samplesPerNote) {
        arpSampleAccum_ -= samplesPerNote;
        triggerArpNote(0);  // Start at buffer boundary for clean attack
    }
}

void GPUAudioSynthDemo::triggerArpNote(uint32_t sampleOffset) {
    if (arpActiveStrings_.empty() || !synth_) return;

    int stringToPlay = -1;
    int numStrings = static_cast<int>(arpActiveStrings_.size());

    switch (arpPattern_) {
        case ArpPattern::Up:
            stringToPlay = arpActiveStrings_[arpStep_ % numStrings];
            arpStep_ = (arpStep_ + 1) % numStrings;
            break;

        case ArpPattern::Down:
            stringToPlay = arpActiveStrings_[(numStrings - 1) - (arpStep_ % numStrings)];
            arpStep_ = (arpStep_ + 1) % numStrings;
            break;

        case ArpPattern::UpDown:
            if (numStrings == 1) {
                stringToPlay = arpActiveStrings_[0];
            } else {
                stringToPlay = arpActiveStrings_[arpStep_];
                if (arpDirectionUp_) {
                    arpStep_++;
                    if (arpStep_ >= numStrings - 1) {
                        arpDirectionUp_ = false;
                    }
                } else {
                    arpStep_--;
                    if (arpStep_ <= 0) {
                        arpDirectionUp_ = true;
                    }
                }
            }
            break;

        case ArpPattern::Random:
            stringToPlay = arpActiveStrings_[std::rand() % numStrings];
            break;

        case ArpPattern::Tremolo:
            // Pick a random string occasionally, then repeat it
            if (arpTremoloString_ < 0 || (std::rand() % 16) == 0) {
                arpTremoloString_ = arpActiveStrings_[std::rand() % numStrings];
            }
            stringToPlay = arpTremoloString_;
            break;

        case ArpPattern::Cascade:
            // Play groups of 3 notes, each starting one step higher
            {
                int groupSize = 3;
                int noteInGroup = arpStep_ % groupSize;
                int groupStart = (arpStep_ / groupSize) % numStrings;
                int idx = (groupStart + noteInGroup) % numStrings;
                stringToPlay = arpActiveStrings_[idx];
                arpStep_++;
            }
            break;

        default:
            stringToPlay = arpActiveStrings_[0];
    }

    if (stringToPlay >= 0 && stringToPlay < kNumStrings) {
        // Vary pluck position and amplitude slightly for more organic feel
        float pluckPos = 0.3f + (std::rand() % 100) / 250.0f;  // 0.3-0.7
        float amp = 0.5f + (std::rand() % 100) / 200.0f;       // 0.5-1.0

        synth_->pluck(stringToPlay, pluckPos, amp, sampleOffset);

        // Start visual animation
        StringAnimation& anim = stringAnimations_[stringToPlay];
        anim.active = true;
        anim.startTime = animationTime_;
        anim.pluckPosition = pluckPos;
        anim.amplitude = amp;
        anim.frequency = strings_[stringToPlay].frequency;
    }
}

void GPUAudioSynthDemo::update(float deltaTime) {
    if (suspended_) return;
    animationTime_ += deltaTime;

    // Update arpeggiator
    updateArpeggiator(deltaTime);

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
    layoutScale_ = !nativeRendering_ && window_ ? window_->effectiveScale() : 1.0f;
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
    SkFont freqFont(getFontManager()->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 10);
    freqFont.setSize(10 * layoutScale_);
    for (int i = 0; i < kNumStrings; i += 7) {  // Every octave
        char freqText[32];
        snprintf(freqText, sizeof(freqText), "%.0f Hz", strings_[i].frequency);
        canvas->drawString(freqText, stringRight + 8, strings_[i].y + 4, freqFont, freqPaint);
    }

    // Draw instruction text
    SkPaint textPaint;
    textPaint.setColor(SkColorSetARGB(180, 255, 255, 255));
    textPaint.setAntiAlias(true);
    SkFont textFont(getFontManager()->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 12);
    textFont.setSize(12 * layoutScale_);
    canvas->drawString("Click chord bar, then strum strings", w / 2 - 120 * layoutScale_, h - 8, textFont, textPaint);
}

void GPUAudioSynthDemo::drawChordBars(SkCanvas* canvas, float top, float height) {
    float totalWidth = layoutRight_ - layoutLeft_;
    float barWidth = (totalWidth - kChordBarMargin * (chords_.size() - 1)) / chords_.size();

    chordBarLayout_.clear();

    SkFont font(getFontManager()->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 16);
    font.setSize(16 * layoutScale_);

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
        float textX = x + (barWidth - font.measureText(name.c_str(), name.size(), SkTextEncoding::kUTF8)) / 2;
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

    SkFont font(getFontManager()->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 11 * layoutScale_);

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
    if (!window_ || suspended_) return;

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
    if (suspended_) return;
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
#ifdef MGFX_HAS_IMGUI
    ImGui::Begin("GPU Autoharp");

    // Scale selection
    ImGui::Text("Scale");
    if (synth_) {
        const char* scaleNames[] = {
            "C Major (Western)",
            "Hijaz (Arabic)",
            "Bayati (Arabic)",
            "Phrygian Dominant",
            "Double Harmonic",
            "Hungarian Minor"
        };
        int currentScale = static_cast<int>(synth_->scale());
        if (ImGui::Combo("##Scale", &currentScale, scaleNames, 6)) {
            synth_->setScale(static_cast<GPUSynthesizer::Scale>(currentScale));
            updateStringsFromScale();
            initChords();
            selectChord(0);
        }
    }

    ImGui::Separator();

    // Chord/Jins selection
    ImGui::Text("Mode");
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

    // Arpeggiator
    ImGui::Text("Arpeggiator");
    ImGui::Checkbox("Enable", &arpEnabled_);
    if (arpEnabled_) {
        // Pattern selection
        const char* patternNames[] = {"Up", "Down", "Up-Down", "Random", "Tremolo", "Cascade"};
        int patternIdx = static_cast<int>(arpPattern_);
        if (ImGui::Combo("Pattern", &patternIdx, patternNames, 6)) {
            arpPattern_ = static_cast<ArpPattern>(patternIdx);
            arpStep_ = 0;
            arpDirectionUp_ = true;
        }

        // Note division
        const char* divisionNames[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
        int divisionIdx = static_cast<int>(arpDivision_);
        if (ImGui::Combo("Division", &divisionIdx, divisionNames, 6)) {
            arpDivision_ = static_cast<ArpDivision>(divisionIdx);
        }

        // Tempo
        ImGui::SliderFloat("Tempo", &arpTempo_, 40.0f, 300.0f, "%.0f BPM");
    }

    ImGui::Separator();

    // Sympathetic resonance
    ImGui::Text("Resonance");
    if (synth_) {
        bool resonance = synth_->resonanceEnabled();
        if (ImGui::Checkbox("Sympathetic Resonance", &resonance)) {
            synth_->setResonanceEnabled(resonance);
        }
        if (resonance) {
            float amount = synth_->resonanceAmount();
            if (ImGui::SliderFloat("Res. Amount", &amount, 0.0f, 1.0f)) {
                synth_->setResonanceAmount(amount);
            }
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
#endif
}

void GPUAudioSynthDemo::setVolume(float vol) {
    volume_ = std::clamp(vol, 0.f, 1.f);
    if (audioGen_) {
        audioGen_->setVolume(suspended_ ? 0.f : volume_);
    }
}

float GPUAudioSynthDemo::volume() const {
    return volume_;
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

MGFXSynthSettings GPUAudioSynthDemo::settings() const {
    auto value = MGFXSynthDefaultSettings();
    value.scale = static_cast<int32_t>(synth_->scale());
    value.chord = selectedChord_;
    value.pattern = static_cast<int32_t>(arpPattern_);
    value.division = static_cast<int32_t>(arpDivision_);
    value.arpeggiator = arpEnabled_;
    value.resonance = synth_->resonanceEnabled();
    value.tempo = arpTempo_;
    value.resonanceAmount = synth_->resonanceAmount();
    value.volume = volume();
    value.damping = damping();
    return value;
}

void GPUAudioSynthDemo::applySettings(const MGFXSynthSettings& value) {
    const auto scale = static_cast<GPUSynthesizer::Scale>(std::clamp(value.scale, 0, 5));
    if (synth_->scale() != scale) {
        cancelPointer();
        synth_->setScale(scale);
        stringAnimations_ = {};
        updateStringsFromScale();
        initChords();
        selectChord(0);
    }
    const int chord = std::clamp(value.chord, 0, static_cast<int>(chords_.size()) - 1);
    if (selectedChord_ != chord) selectChord(chord);
    const auto pattern = static_cast<ArpPattern>(std::clamp(value.pattern, 0, 5));
    if (pattern != arpPattern_ || value.arpeggiator != arpEnabled_) {
        arpStep_ = 0;
        arpDirectionUp_ = true;
        arpSampleAccum_ = 0;
    }
    arpPattern_ = pattern;
    arpDivision_ = static_cast<ArpDivision>(std::clamp(value.division, 0, 5));
    arpEnabled_ = value.arpeggiator;
    arpTempo_ = std::clamp(value.tempo, 40.f, 300.f);
    synth_->setResonanceEnabled(value.resonance);
    synth_->setResonanceAmount(value.resonanceAmount);
    setVolume(value.volume);
    setDamping(value.damping);
}

int GPUAudioSynthDemo::activeVoiceCount() const {
    return static_cast<int>(std::count_if(synth_->voices().begin(), synth_->voices().end(),
                                        [](const Voice& voice) { return voice.active; }));
}

void GPUAudioSynthDemo::cancelPointer() {
    dragging_ = false;
    dragStringIndex_ = -1;
    dragAmplitude_ = 0;
    pressedChord_ = hoveredChord_ = -1;
    strummedStrings_.fill(false);
}

void GPUAudioSynthDemo::setSuspended(bool suspended) {
    suspended_ = suspended;
    if (audioGen_) audioGen_->setVolume(suspended ? 0.f : volume_);
    if (suspended) cancelPointer();
}

void GPUAudioSynthDemo::renderNative(SkCanvas* canvas, int width, int height, bool controlsVisible) {
    if (!window_ || width <= 0 || height <= 0) return;
    const float logicalWidth = float(std::max(1, window_->width()));
    const float logicalHeight = float(std::max(1, window_->height()));
    const float availableWidth = logicalWidth - (controlsVisible && logicalWidth >= 850 ? 378.f : 0.f);
    const float virtualWidth = std::max(760.f, availableWidth);
    nativeFit_ = availableWidth / virtualWidth;
    canvas->save();
    canvas->scale(float(width) / logicalWidth * nativeFit_, float(height) / logicalHeight * nativeFit_);
    nativeRendering_ = true;
    render(canvas, int(virtualWidth), int(logicalHeight / nativeFit_));
    nativeRendering_ = false;
    canvas->restore();
}

void GPUAudioSynthDemo::nativePointer(int phase, float x, float y) {
    if (phase == 3) { cancelPointer(); return; }
    x /= nativeFit_;
    y /= nativeFit_;
    if (phase == 0) onMouseDown(x, y);
    else if (phase == 1) onMouseMove(x, y);
    else onMouseUp(x, y);
}

void GPUAudioSynthDemo::strum() {
    if (suspended_) return;
    for (int i = 0; i < kNumStrings; ++i) {
        if (!isStringInChord(i)) continue;
        synth_->pluck(i, 0.4f, 0.7f);
        stringAnimations_[i] = {true, animationTime_, 0.4f, 0.7f, strings_[i].frequency};
    }
}

} // namespace mgfx
