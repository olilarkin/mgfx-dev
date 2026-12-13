#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_dialogs.h>
#include <mgfx/mgfx_popup_menu.h>
#include <string>
#include <vector>

class DialogsTest {
public:
    DialogsTest();

    void setNativeWindow(void* nativeWindow);
    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    void onImGui();

private:
    void buildSampleMenus();
    void showContextMenu(float x, float y);

    std::unique_ptr<mgfx::dialogs::DialogContext> mDialogs;
    void* mNativeWindow = nullptr;

    // State for displaying results
    std::string mLastResult;
    std::string mClipboardContent;
    mgfx::dialogs::Color mPickedColor{128, 64, 192, 255};
    std::vector<std::filesystem::path> mSelectedFiles;

    // Popup menu state
    std::unique_ptr<mgfx::dialogs::PopupMenu> mContextMenu;
    std::unique_ptr<mgfx::dialogs::PopupMenu> mEditMenu;
    int mSelectedViewMode = 0;  // For radio-style menu demo
};
