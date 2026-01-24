#pragma once

#include "mgfx_waveform.h"
#include "mgfx_dialogs.h"
#include "mgfx_player.h"
#include <atomic>
#include <string>
#include <memory>

class SkCanvas;

namespace mgfx {
class Context;
class Window;
struct Event;
}

class WaveformDemo {
public:
    WaveformDemo(mgfx::Context& ctx, mgfx::Window* window);
    ~WaveformDemo();

    void loadFile(const std::string& path);
    void render(SkCanvas* canvas);
    void handleEvent(const mgfx::Event& event);

private:
    void togglePlayback();
    void updatePlaybackState();

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    mgfx::WaveformEditor editor_;
    std::string currentFilePath_;
    std::string statusMessage_;

    // Audio playback
    std::unique_ptr<mgfx::AudioPlayer> player_;
    std::atomic<uint64_t> currentPlayheadSample_{0};
    bool isPlaying_ = false;
    bool loopSelection_ = false;

    // Dialog context for popup menus
    std::unique_ptr<mgfx::dialogs::DialogContext> dialogContext_;
};
