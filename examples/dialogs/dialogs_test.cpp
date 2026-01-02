#include "dialogs_test.h"

#ifdef MGFX_HAS_IMGUI
#include "imgui.h"
#endif

DialogsTest::DialogsTest()
{
    // Build sample menus
    buildSampleMenus();
}

void DialogsTest::setNativeWindow(void* nativeWindow)
{
    mNativeWindow = nativeWindow;
    // Create dialog context with the native window for proper coordinate handling
    mDialogs = std::make_unique<mgfx::dialogs::DialogContext>(nativeWindow);
}

void DialogsTest::buildSampleMenus()
{
    using namespace mgfx::dialogs;

    // Build a context menu using the builder pattern
    mContextMenu = PopupMenuBuilder()
        .item("Cut", 1)
        .item("Copy", 2)
        .disabledItem("Paste", 3)
        .separator()
        .beginSubmenu("More Options", 100)
            .item("Option A", 101)
            .item("Option B", 102)
            .checkedItem("Option C (checked)", 103)
        .endSubmenu()
        .separator()
        .item("Select All", 4)
        .build();

    // Build an edit menu manually (alternative approach)
    mEditMenu = std::make_unique<PopupMenu>("Edit");
    mEditMenu->addItem("Undo", MenuItemFlags::None, 10);
    mEditMenu->addItem("Redo", MenuItemFlags::Disabled, 11);
    mEditMenu->addSeparator();
    mEditMenu->addItem("Cut", MenuItemFlags::None, 12);
    mEditMenu->addItem("Copy", MenuItemFlags::None, 13);
    mEditMenu->addItem("Paste", MenuItemFlags::None, 14);
    mEditMenu->addSeparator();
    mEditMenu->addTitle("View Mode");
    mEditMenu->addItem("List View", MenuItemFlags::None, 20);
    mEditMenu->addItem("Icon View", MenuItemFlags::None, 21);
    mEditMenu->addItem("Detail View", MenuItemFlags::None, 22);
    mEditMenu->setRadioCheckedByTag(20 + mSelectedViewMode);
}

void DialogsTest::showContextMenu(float x, float y)
{
    if (!mContextMenu) return;

    auto selection = mDialogs->showPopupMenu(*mContextMenu, x, y);
    if (selection.hasSelection()) {
        mLastResult = "Menu selected: tag=" + std::to_string(selection.tag) +
                      " index=" + std::to_string(selection.index);
    } else {
        mLastResult = "Menu cancelled";
    }
}

void DialogsTest::onRender(WGPURenderPassEncoder encoder) {
    (void)encoder;
    // No custom rendering - using ImGui only
}

void DialogsTest::onEvent(const mgfx::Event& event) {
    // Show context menu on right-click (SDL button 3 = right)
    if (event.type == mgfx::Event::Type::MouseButtonDown) {
        if (event.button.button == 3) {
            showContextMenu(event.button.x, event.button.y);
        }
    }
}

void DialogsTest::onImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(400, 500), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Dialogs Test")) {

        // Clipboard section
        if (ImGui::CollapsingHeader("Clipboard", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("Get Clipboard Text")) {
                if (auto text = mgfx::dialogs::getClipboardText()) {
                    mClipboardContent = *text;
                    mLastResult = "Got clipboard: " + mClipboardContent;
                } else {
                    mClipboardContent.clear();
                    mLastResult = "Clipboard empty or not text";
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Set Clipboard Text")) {
                if (mgfx::dialogs::setClipboardText("Hello from mgfx dialogs!")) {
                    mLastResult = "Set clipboard text successfully";
                } else {
                    mLastResult = "Failed to set clipboard";
                }
            }

            if (!mClipboardContent.empty()) {
                ImGui::TextWrapped("Content: %s", mClipboardContent.c_str());
            }
        }

        ImGui::Separator();

        // URL section
        if (ImGui::CollapsingHeader("URL", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("Open URL (example.com)")) {
                if (mgfx::dialogs::openURL("https://example.com")) {
                    mLastResult = "Opened URL successfully";
                } else {
                    mLastResult = "Failed to open URL";
                }
            }
        }

        ImGui::Separator();

        // Message Box section
        if (ImGui::CollapsingHeader("Message Box", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("OK Dialog")) {
                mDialogs->showMessageBox(
                    "This is a simple message.",
                    "Information",
                    mgfx::dialogs::MessageBoxType::OK
                );
                mLastResult = "Result: OK";
            }

            ImGui::SameLine();
            if (ImGui::Button("Yes/No Dialog")) {
                auto result = mDialogs->showMessageBox(
                    "Do you want to continue?",
                    "Confirm",
                    mgfx::dialogs::MessageBoxType::YesNo
                );
                mLastResult = "Result: " + std::string(
                    result == mgfx::dialogs::MessageBoxResult::Yes ? "Yes" : "No"
                );
            }

            if (ImGui::Button("Yes/No/Cancel Dialog")) {
                auto result = mDialogs->showMessageBox(
                    "Save changes before closing?",
                    "Save Changes",
                    mgfx::dialogs::MessageBoxType::YesNoCancel
                );
                const char* resultStr = "Cancel";
                if (result == mgfx::dialogs::MessageBoxResult::Yes) resultStr = "Yes";
                else if (result == mgfx::dialogs::MessageBoxResult::No) resultStr = "No";
                mLastResult = "Result: " + std::string(resultStr);
            }
        }

        ImGui::Separator();

        // File Dialogs section
        if (ImGui::CollapsingHeader("File Dialogs", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("Open File")) {
                auto path = mDialogs->promptForFile(
                    mgfx::dialogs::FileDialogMode::Open,
                    "txt;md;cpp;h",
                    std::filesystem::current_path()
                );
                if (path) {
                    mLastResult = "Selected: " + path->string();
                    mSelectedFiles = {*path};
                } else {
                    mLastResult = "Cancelled";
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Save File")) {
                auto path = mDialogs->promptForFile(
                    mgfx::dialogs::FileDialogMode::Save,
                    "txt",
                    std::filesystem::current_path() / "untitled.txt"
                );
                if (path) {
                    mLastResult = "Save to: " + path->string();
                } else {
                    mLastResult = "Cancelled";
                }
            }

            if (ImGui::Button("Open Multiple Files")) {
                auto paths = mDialogs->promptForFiles(
                    "txt;md;cpp;h",
                    std::filesystem::current_path()
                );
                if (!paths.empty()) {
                    mSelectedFiles = paths;
                    mLastResult = "Selected " + std::to_string(paths.size()) + " files";
                } else {
                    mLastResult = "Cancelled";
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Select Directory")) {
                auto path = mDialogs->promptForDirectory(
                    std::filesystem::current_path()
                );
                if (path) {
                    mLastResult = "Directory: " + path->string();
                } else {
                    mLastResult = "Cancelled";
                }
            }

            // Show selected files
            if (!mSelectedFiles.empty()) {
                ImGui::Text("Selected files:");
                for (const auto& f : mSelectedFiles) {
                    ImGui::BulletText("%s", f.filename().string().c_str());
                }
            }
        }

        ImGui::Separator();

        // Color Picker section
        if (ImGui::CollapsingHeader("Color Picker", ImGuiTreeNodeFlags_DefaultOpen)) {
            float col[4] = {
                mPickedColor.r / 255.0f,
                mPickedColor.g / 255.0f,
                mPickedColor.b / 255.0f,
                mPickedColor.a / 255.0f
            };
            ImGui::ColorEdit4("Current Color", col, ImGuiColorEditFlags_NoInputs);

            if (ImGui::Button("Open Color Picker")) {
                mDialogs->showColorPicker(
                    mPickedColor,
                    "Pick a Color",
                    [this](const mgfx::dialogs::Color& c) {
                        mPickedColor = c;
                        mLastResult = "Color changed: R=" + std::to_string(c.r) +
                                      " G=" + std::to_string(c.g) +
                                      " B=" + std::to_string(c.b);
                    }
                );
                mLastResult = "Color picker opened";
            }

            ImGui::SameLine();
            if (ImGui::Button("Close Color Picker")) {
                mDialogs->closeColorPicker();
                mLastResult = "Color picker closed";
            }
        }

        ImGui::Separator();

        // Popup Menu section
        if (ImGui::CollapsingHeader("Popup Menus", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextWrapped("Right-click anywhere in the window to show context menu");

            ImGui::Spacing();

            if (ImGui::Button("Show Context Menu Here")) {
                // Get button position for menu anchor
                ImVec2 buttonPos = ImGui::GetItemRectMin();
                ImVec2 buttonSize = ImGui::GetItemRectSize();

                // Show menu below the button
                mgfx::dialogs::Rect anchor{buttonPos.x, buttonPos.y, buttonSize.x, buttonSize.y};
                auto selection = mDialogs->showPopupMenuAnchored(*mContextMenu, anchor, true);
                if (selection.hasSelection()) {
                    mLastResult = "Context menu: tag=" + std::to_string(selection.tag);
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Show Edit Menu")) {
                ImVec2 buttonPos = ImGui::GetItemRectMin();
                ImVec2 buttonSize = ImGui::GetItemRectSize();
                mgfx::dialogs::Rect anchor{buttonPos.x, buttonPos.y, buttonSize.x, buttonSize.y};

                // Update radio selection before showing
                mEditMenu->setRadioCheckedByTag(20 + mSelectedViewMode);

                auto selection = mDialogs->showPopupMenuAnchored(*mEditMenu, anchor, true);
                if (selection.hasSelection()) {
                    // Handle view mode changes
                    if (selection.tag >= 20 && selection.tag <= 22) {
                        mSelectedViewMode = selection.tag - 20;
                        const char* modes[] = {"List", "Icon", "Detail"};
                        mLastResult = "View mode: " + std::string(modes[mSelectedViewMode]);
                    } else {
                        mLastResult = "Edit menu: tag=" + std::to_string(selection.tag);
                    }
                }
            }

            // Show current view mode
            const char* modes[] = {"List View", "Icon View", "Detail View"};
            ImGui::Text("Current view mode: %s", modes[mSelectedViewMode]);

            ImGui::Spacing();

            // Menu with prefix demo
            if (ImGui::Button("Show Numbered Menu")) {
                using namespace mgfx::dialogs;

                auto numberedMenu = PopupMenuBuilder("Numbered Items")
                    .prefix(MenuPrefix::Numbers)
                    .item("First Item", 1)
                    .item("Second Item", 2)
                    .item("Third Item", 3)
                    .item("Fourth Item", 4)
                    .item("Fifth Item", 5)
                    .build();

                ImVec2 buttonPos = ImGui::GetItemRectMin();
                ImVec2 buttonSize = ImGui::GetItemRectSize();
                Rect anchor{buttonPos.x, buttonPos.y, buttonSize.x, buttonSize.y};

                auto selection = mDialogs->showPopupMenuAnchored(*numberedMenu, anchor, true);
                if (selection.hasSelection()) {
                    mLastResult = "Numbered menu: item " + std::to_string(selection.tag);
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Show Zero-Padded Menu")) {
                using namespace mgfx::dialogs;

                auto paddedMenu = PopupMenuBuilder("Padded Items")
                    .prefix(MenuPrefix::ZeroPad2)
                    .item("Item A", 1)
                    .item("Item B", 2)
                    .item("Item C", 3)
                    .item("Item D", 4)
                    .item("Item E", 5)
                    .build();

                ImVec2 buttonPos = ImGui::GetItemRectMin();
                ImVec2 buttonSize = ImGui::GetItemRectSize();
                Rect anchor{buttonPos.x, buttonPos.y, buttonSize.x, buttonSize.y};

                auto selection = mDialogs->showPopupMenuAnchored(*paddedMenu, anchor, true);
                if (selection.hasSelection()) {
                    mLastResult = "Padded menu: item " + std::to_string(selection.tag);
                }
            }
        }

        ImGui::Separator();

        // Last result display
        ImGui::TextWrapped("Last Result: %s", mLastResult.c_str());
    }
    ImGui::End();
#endif
}
