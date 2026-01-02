#include "dialogs_test.h"

#ifdef MGFX_HAS_IMGUI
#include "imgui.h"
#endif

DialogsTest::DialogsTest()
{
    // Pass nullptr for standalone dialogs (no parent window for sheets)
    mDialogs = std::make_unique<mgfx::dialogs::DialogContext>(nullptr);
}

void DialogsTest::onRender(WGPURenderPassEncoder encoder) {
    (void)encoder;
    // No custom rendering - using ImGui only
}

void DialogsTest::onEvent(const mgfx::Event& event) {
    (void)event;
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

        // Last result display
        ImGui::TextWrapped("Last Result: %s", mLastResult.c_str());
    }
    ImGui::End();
#endif
}
