/**
 * Cmajor JIT Audio Demo
 *
 * Demonstrates the mgfx::CmajorEngine for real-time audio synthesis.
 * Loads a Cmajor patch and provides an interactive piano keyboard.
 *
 * Usage:
 *   cmajor_demo --library /path/to/libCmajPerformer.dylib --patch /path/to/patch.cmajorpatch
 */

#include "example_app.h"
#include "mgfx.h"

#ifdef MGFX_HAS_CMAJOR
#include "mgfx_cmajor.h"
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_canvas.h"
#include "include/core/SkCanvas.h"
#endif

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_log.h>

#include <cmath>
#include <array>
#include <iostream>

namespace {

// Piano key state
struct KeyState {
    int note;
    bool isBlack;
    bool pressed = false;
};

// Piano keyboard layout (2 octaves starting at C4)
constexpr int kBaseNote = 60;  // Middle C
constexpr int kNumOctaves = 2;
constexpr int kWhiteKeysPerOctave = 7;
constexpr int kNumWhiteKeys = kNumOctaves * kWhiteKeysPerOctave + 1;

// Computer keyboard to MIDI note mapping (QWERTY layout)
const std::array<std::pair<SDL_Scancode, int>, 17> kKeyboardMap = {{
    {SDL_SCANCODE_A, 60},  // C4
    {SDL_SCANCODE_W, 61},  // C#4
    {SDL_SCANCODE_S, 62},  // D4
    {SDL_SCANCODE_E, 63},  // D#4
    {SDL_SCANCODE_D, 64},  // E4
    {SDL_SCANCODE_F, 65},  // F4
    {SDL_SCANCODE_T, 66},  // F#4
    {SDL_SCANCODE_G, 67},  // G4
    {SDL_SCANCODE_Y, 68},  // G#4
    {SDL_SCANCODE_H, 69},  // A4
    {SDL_SCANCODE_U, 70},  // A#4
    {SDL_SCANCODE_J, 71},  // B4
    {SDL_SCANCODE_K, 72},  // C5
    {SDL_SCANCODE_O, 73},  // C#5
    {SDL_SCANCODE_L, 74},  // D5
    {SDL_SCANCODE_P, 75},  // D#5
    {SDL_SCANCODE_SEMICOLON, 76},  // E5
}};

class CmajorDemo {
public:
    CmajorDemo (const std::string& libraryPath, const std::string& patchPath)
        : libraryPath_ (libraryPath), patchPath_ (patchPath) {}

    bool init() {
#ifdef MGFX_HAS_CMAJOR
        // Configure Cmajor engine
        mgfx::CmajorEngine::Config config;
        config.libraryPath = libraryPath_;
        config.sampleRate = 44100;
        config.blockSize = 256;
        config.outputChannels = 2;

        engine_ = std::make_unique<mgfx::CmajorEngine> (config);

        if (! engine_->isValid()) {
            SDL_LogError (SDL_LOG_CATEGORY_APPLICATION,
                          "Failed to create CmajorEngine: %s", engine_->lastError().c_str());
            return false;
        }

        // Load the patch
        if (! engine_->loadPatch (patchPath_, true)) {
            SDL_LogError (SDL_LOG_CATEGORY_APPLICATION,
                          "Failed to load patch: %s", engine_->lastError().c_str());
            return false;
        }

        SDL_Log ("Loaded patch: %s", engine_->patchName().c_str());
        SDL_Log ("Description: %s", engine_->patchDescription().c_str());

        // Start audio
        engine_->start();
        return true;
#else
        SDL_LogError (SDL_LOG_CATEGORY_APPLICATION,
                      "Cmajor support not enabled. Build with -DMGFX_ENABLE_CMAJOR=ON");
        return false;
#endif
    }

    void shutdown() {
#ifdef MGFX_HAS_CMAJOR
        if (engine_) {
            engine_->stop();
            engine_.reset();
        }
#endif
    }

    void handleEvent (const mgfx::Event& event) {
#ifdef MGFX_HAS_CMAJOR
        if (! engine_) return;

        switch (event.type) {
            case mgfx::Event::Type::KeyDown:
                if (! event.key.repeat) {
                    handleKeyDown (static_cast<SDL_Scancode> (event.key.scancode));
                }
                break;
            case mgfx::Event::Type::KeyUp:
                handleKeyUp (static_cast<SDL_Scancode> (event.key.scancode));
                break;
            case mgfx::Event::Type::MouseButtonDown:
                handleMouseDown (event.button.x, event.button.y);
                break;
            case mgfx::Event::Type::MouseButtonUp:
                handleMouseUp();
                break;
            case mgfx::Event::Type::MouseMotion:
                if (mousePressed_) {
                    handleMouseDrag (event.motion.x, event.motion.y);
                }
                break;
            default:
                break;
        }
#else
        (void) event;
#endif
    }

#ifdef MGFX_HAS_GRAPHITE
    void render (SkCanvas* skCanvas) {
        mgfx::Canvas2D canvas (skCanvas);

        int width = canvas.width();
        int height = canvas.height();

        // Draw background
        canvas.setFillStyle ("#282832");
        canvas.fillRect (0, 0, static_cast<float> (width), static_cast<float> (height));

        // Draw title
        canvas.setFillStyle ("#ffffff");
        canvas.setFont ("24px sans-serif");
        canvas.setTextAlign (mgfx::TextAlign::Center);
        canvas.fillText ("Cmajor Synth Demo", static_cast<float> (width) / 2.0f, 40.0f);

        // Draw patch info
        canvas.setFont ("16px sans-serif");
#ifdef MGFX_HAS_CMAJOR
        if (engine_) {
            canvas.fillText (engine_->patchName().c_str(), static_cast<float> (width) / 2.0f, 70.0f);
        }
#endif

        // Draw instructions
        canvas.setFont ("14px sans-serif");
        canvas.setFillStyle ("#b4b4b4");
        canvas.fillText ("Use computer keyboard (A-L, W-P) or click piano keys",
                         static_cast<float> (width) / 2.0f, static_cast<float> (height) - 30.0f);

        // Calculate piano dimensions
        float keyboardY = 120.0f;
        float keyboardHeight = static_cast<float> (height) - keyboardY - 60.0f;
        float whiteKeyWidth = static_cast<float> (width - 40) / static_cast<float> (kNumWhiteKeys);
        float blackKeyWidth = whiteKeyWidth * 0.6f;
        float blackKeyHeight = keyboardHeight * 0.6f;

        // Store keyboard bounds for mouse handling
        keyboardX_ = 20.0f;
        keyboardY_ = keyboardY;
        whiteKeyWidth_ = whiteKeyWidth;
        keyboardHeight_ = keyboardHeight;

        // Draw white keys
        float x = keyboardX_;
        for (int octave = 0; octave < kNumOctaves; ++octave) {
            for (int key = 0; key < kWhiteKeysPerOctave; ++key) {
                int note = kBaseNote + octave * 12 + getWhiteKeyOffset (key);
                bool pressed = isNotePressed (note);

                // Key background
                if (pressed) {
                    canvas.setFillStyle ("#c8c8dc");
                } else {
                    canvas.setFillStyle ("#ffffff");
                }
                canvas.fillRect (x + 1, keyboardY, whiteKeyWidth - 2, keyboardHeight);

                // Key border
                canvas.setStrokeStyle ("#646464");
                canvas.setLineWidth (1.0f);
                canvas.strokeRect (x + 1, keyboardY, whiteKeyWidth - 2, keyboardHeight);

                x += whiteKeyWidth;
            }
        }
        // Final C
        {
            int note = kBaseNote + kNumOctaves * 12;
            bool pressed = isNotePressed (note);
            if (pressed) {
                canvas.setFillStyle ("#c8c8dc");
            } else {
                canvas.setFillStyle ("#ffffff");
            }
            canvas.fillRect (x + 1, keyboardY, whiteKeyWidth - 2, keyboardHeight);
            canvas.setStrokeStyle ("#646464");
            canvas.strokeRect (x + 1, keyboardY, whiteKeyWidth - 2, keyboardHeight);
        }

        // Draw black keys
        for (int octave = 0; octave < kNumOctaves; ++octave) {
            // Black keys pattern: 2, skip, 3
            int blackKeys[] = {1, 3, 6, 8, 10};  // Offsets within octave
            float blackKeyPositions[] = {0.75f, 1.75f, 3.75f, 4.75f, 5.75f};  // White key positions

            for (int i = 0; i < 5; ++i) {
                int note = kBaseNote + octave * 12 + blackKeys[i];
                float bx = keyboardX_ + (octave * kWhiteKeysPerOctave + blackKeyPositions[i]) * whiteKeyWidth;
                bool pressed = isNotePressed (note);

                if (pressed) {
                    canvas.setFillStyle ("#505064");
                } else {
                    canvas.setFillStyle ("#1e1e1e");
                }
                canvas.fillRect (bx - blackKeyWidth / 2, keyboardY, blackKeyWidth, blackKeyHeight);
            }
        }
    }
#endif

private:
    std::string libraryPath_;
    std::string patchPath_;

#ifdef MGFX_HAS_CMAJOR
    std::unique_ptr<mgfx::CmajorEngine> engine_;
#endif

    std::array<bool, 128> noteStates_ = {};
    bool mousePressed_ = false;
    int mouseDragNote_ = -1;

    // Keyboard layout
    float keyboardX_ = 0;
    float keyboardY_ = 0;
    float whiteKeyWidth_ = 0;
    float keyboardHeight_ = 0;

    int getWhiteKeyOffset (int whiteKeyIndex) {
        // Convert white key index (0-6) to semitone offset
        static const int offsets[] = {0, 2, 4, 5, 7, 9, 11};
        return offsets[whiteKeyIndex % 7];
    }

    bool isNotePressed (int note) {
        return note >= 0 && note < 128 && noteStates_[static_cast<size_t> (note)];
    }

    void noteOn (int note) {
#ifdef MGFX_HAS_CMAJOR
        if (note >= 0 && note < 128 && ! noteStates_[static_cast<size_t> (note)]) {
            noteStates_[static_cast<size_t> (note)] = true;
            if (engine_) {
                engine_->sendNoteOn (0, note, 100);
            }
        }
#else
        (void) note;
#endif
    }

    void noteOff (int note) {
#ifdef MGFX_HAS_CMAJOR
        if (note >= 0 && note < 128 && noteStates_[static_cast<size_t> (note)]) {
            noteStates_[static_cast<size_t> (note)] = false;
            if (engine_) {
                engine_->sendNoteOff (0, note, 0);
            }
        }
#else
        (void) note;
#endif
    }

    void handleKeyDown (SDL_Scancode scancode) {
        for (const auto& [sc, note] : kKeyboardMap) {
            if (sc == scancode) {
                noteOn (note);
                break;
            }
        }
    }

    void handleKeyUp (SDL_Scancode scancode) {
        for (const auto& [sc, note] : kKeyboardMap) {
            if (sc == scancode) {
                noteOff (note);
                break;
            }
        }
    }

    int getNoteAtPosition (float x, float y) {
        if (y < keyboardY_ || y > keyboardY_ + keyboardHeight_) return -1;
        if (x < keyboardX_) return -1;

        // Check black keys first (they're on top)
        float blackKeyHeight = keyboardHeight_ * 0.6f;
        if (y < keyboardY_ + blackKeyHeight) {
            float blackKeyWidth = whiteKeyWidth_ * 0.6f;
            for (int octave = 0; octave < kNumOctaves; ++octave) {
                int blackKeys[] = {1, 3, 6, 8, 10};
                float blackKeyPositions[] = {0.75f, 1.75f, 3.75f, 4.75f, 5.75f};

                for (int i = 0; i < 5; ++i) {
                    float bx = keyboardX_ + (octave * kWhiteKeysPerOctave + blackKeyPositions[i]) * whiteKeyWidth_;
                    if (x >= bx - blackKeyWidth / 2 && x <= bx + blackKeyWidth / 2) {
                        return kBaseNote + octave * 12 + blackKeys[i];
                    }
                }
            }
        }

        // Check white keys
        int whiteKeyIndex = static_cast<int> ((x - keyboardX_) / whiteKeyWidth_);
        if (whiteKeyIndex >= 0 && whiteKeyIndex < kNumWhiteKeys) {
            int octave = whiteKeyIndex / kWhiteKeysPerOctave;
            int keyInOctave = whiteKeyIndex % kWhiteKeysPerOctave;
            return kBaseNote + octave * 12 + getWhiteKeyOffset (keyInOctave);
        }

        return -1;
    }

    void handleMouseDown (float x, float y) {
        mousePressed_ = true;
        int note = getNoteAtPosition (x, y);
        if (note >= 0) {
            mouseDragNote_ = note;
            noteOn (note);
        }
    }

    void handleMouseUp() {
        mousePressed_ = false;
        if (mouseDragNote_ >= 0) {
            noteOff (mouseDragNote_);
            mouseDragNote_ = -1;
        }
    }

    void handleMouseDrag (float x, float y) {
        int note = getNoteAtPosition (x, y);
        if (note != mouseDragNote_) {
            if (mouseDragNote_ >= 0) {
                noteOff (mouseDragNote_);
            }
            mouseDragNote_ = note;
            if (note >= 0) {
                noteOn (note);
            }
        }
    }
};

}  // namespace

int main (int argc, char* argv[]) {
    mgfx::ArgParser args ("cmajor_demo", "Cmajor JIT Audio Synthesis Demo");

    std::string libraryPath;
    std::string patchPath;

    args.addString ("library", 'l', "Path to libCmajPerformer.dylib", &libraryPath);
    args.addString ("patch", 'p', "Path to .cmajorpatch file", &patchPath);

    if (! args.parse (argc, argv)) {
        return args.help() ? 0 : 1;
    }

    // Check required arguments
    if (libraryPath.empty()) {
        std::cerr << "Error: --library path required" << std::endl;
        args.printHelp();
        return 1;
    }

    if (patchPath.empty()) {
        std::cerr << "Error: --patch path required" << std::endl;
        args.printHelp();
        return 1;
    }

    // Create demo
    CmajorDemo demo (libraryPath, patchPath);

    // Initialize Cmajor engine
    if (! demo.init()) {
        std::cerr << "Failed to initialize Cmajor engine" << std::endl;
        return 1;
    }

    // Create MGFX context
    mgfx::Config config;
    config.title = "Cmajor Synth Demo";
    config.width = 800;
    config.height = 400;
    args.applyToConfig (config);

    auto ctx = mgfx::Context::Create (config);
    if (! ctx) {
        std::cerr << "Failed to create context" << std::endl;
        return 1;
    }

    auto* window = ctx->windows()[0];

    // Set up callbacks
    window->setEventCallback ([&demo] (const mgfx::Event& event) {
        demo.handleEvent (event);
    });

#ifdef MGFX_HAS_GRAPHITE
    window->setSkiaRenderCallback ([&demo] (SkCanvas* skCanvas) {
        demo.render (skCanvas);
    });
#endif

    // Run the application
    ctx->run (args.toRunOptions());

    // Cleanup
    demo.shutdown();

    return 0;
}
