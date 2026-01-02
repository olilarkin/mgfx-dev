#pragma once

#include "mgfx.h"
#include "mgfx_dialogs.h"
#include <string>
#include <vector>

class DialogsTest {
public:
    DialogsTest();

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    void onImGui();

private:
    std::unique_ptr<mgfx::dialogs::DialogContext> mDialogs;

    // State for displaying results
    std::string mLastResult;
    std::string mClipboardContent;
    mgfx::dialogs::Color mPickedColor{128, 64, 192, 255};
    std::vector<std::filesystem::path> mSelectedFiles;
};
