#include "mgfx_textinput.h"
#include "texteditor/editor.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"

// Platform-specific font manager
#if defined(__APPLE__)
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__linux__)
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/core/SkFontScanner.h"
#include <fontconfig/fontconfig.h>
#endif
#include "include/ports/SkFontMgr_empty.h"

#include <algorithm>

namespace mgfx {

// Helper functions since std::min/max can't use the free-standing operator<
inline Editor::TextPosition minPos(
    const Editor::TextPosition& a,
    const Editor::TextPosition& b) {
    return a < b ? a : b;
}

inline Editor::TextPosition maxPos(
    const Editor::TextPosition& a,
    const Editor::TextPosition& b) {
    return a < b ? b : a;
}

namespace {

sk_sp<SkFontMgr> getDefaultFontMgr() {
#if defined(__APPLE__)
    return SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
    return SkFontMgr_New_DirectWrite();
#elif defined(__linux__)
    // Initialize Fontconfig explicitly to avoid crashes
    if (!FcInit()) {
        return SkFontMgr_New_Custom_Empty();
    }
    FcConfig* config = FcConfigGetCurrent();
    if (!config) {
        return SkFontMgr_New_Custom_Empty();
    }
    return SkFontMgr_New_FontConfig(config, nullptr);
#else
    return SkFontMgr_New_Custom_Empty();
#endif
}

SkColor argbToSkColor(uint32_t argb) {
    return SkColorSetARGB(
        (argb >> 24) & 0xFF,
        (argb >> 16) & 0xFF,
        (argb >> 8) & 0xFF,
        argb & 0xFF
    );
}

SkColor4f argbToSkColor4f(uint32_t argb) {
    return SkColor4f::FromColor(argbToSkColor(argb));
}

} // namespace

struct TextInput::Impl {
    Editor editor;
    Editor::TextPosition cursor{0, 0};
    Editor::TextPosition selectionStart{0, 0};
    bool hasSelection_ = false;
    bool focused = false;
    bool multiline = false;

    Options options;
    sk_sp<SkFontMgr> fontMgr;

    ChangeCallback onChange;

    Impl(const Options& opts) : options(opts), multiline(opts.multiline) {
        fontMgr = getDefaultFontMgr();
        editor.setFontMgr(fontMgr);

        // Set up font
        sk_sp<SkTypeface> typeface;
        if (!opts.fontFamily.empty()) {
            typeface = fontMgr->matchFamilyStyle(opts.fontFamily.c_str(), SkFontStyle::Normal());
        }
        if (!typeface) {
            typeface = fontMgr->matchFamilyStyle("sans-serif", SkFontStyle::Normal());
        }
        if (!typeface) {
            typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
        }

        SkFont font(typeface, opts.fontSize);
        editor.setFont(font);
        editor.setWidth(static_cast<int>(opts.width));
    }

    void notifyChange() {
        if (onChange) {
            onChange(getText());
        }
    }

    std::string getText() const {
        std::string result;
        bool first = true;
        for (auto line : editor.text()) {
            if (!first) result += '\n';
            first = false;
            result.append(line.data, line.size);
        }
        return result;
    }

    void setText(const std::string& text) {
        // Clear existing text
        if (editor.lineCount() > 0) {
            Editor::TextPosition start{0, 0};
            auto lastLine = editor.line(editor.lineCount() - 1);
            Editor::TextPosition end{lastLine.size, editor.lineCount() - 1};
            editor.remove(start, end);
        }

        // Insert new text
        Editor::TextPosition pos{0, 0};
        cursor = editor.insert(pos, text.c_str(), text.size());
        selectionStart = cursor;
        hasSelection_ = false;
    }

    bool handleKey(KeyCode key, KeyModifiers mods) {
        using Movement = Editor::Movement;

        bool shift = mods & KeyModifiers::Shift;
        bool ctrl = mods & KeyModifiers::Ctrl;
        bool meta = mods & KeyModifiers::Meta;
        bool cmdOrCtrl = ctrl || meta;

        Movement movement = Movement::kNowhere;

        switch (key) {
            case KeyCode::Left:
                movement = cmdOrCtrl ? Movement::kWordLeft : Movement::kLeft;
                break;
            case KeyCode::Right:
                movement = cmdOrCtrl ? Movement::kWordRight : Movement::kRight;
                break;
            case KeyCode::Up:
                if (!multiline) return false;
                movement = Movement::kUp;
                break;
            case KeyCode::Down:
                if (!multiline) return false;
                movement = Movement::kDown;
                break;
            case KeyCode::Home:
                movement = Movement::kHome;
                break;
            case KeyCode::End:
                movement = Movement::kEnd;
                break;

            case KeyCode::Backspace: {
                if (hasSelection_) {
                    cursor = editor.remove(minPos(cursor, selectionStart),
                                          maxPos(cursor, selectionStart));
                } else if (cursor.fTextByteIndex > 0 || cursor.fParagraphIndex > 0) {
                    auto before = editor.move(Movement::kLeft, cursor);
                    cursor = editor.remove(before, cursor);
                }
                selectionStart = cursor;
                hasSelection_ = false;
                notifyChange();
                return true;
            }

            case KeyCode::Delete: {
                if (hasSelection_) {
                    cursor = editor.remove(minPos(cursor, selectionStart),
                                          maxPos(cursor, selectionStart));
                } else {
                    auto after = editor.move(Movement::kRight, cursor);
                    cursor = editor.remove(cursor, after);
                }
                selectionStart = cursor;
                hasSelection_ = false;
                notifyChange();
                return true;
            }

            case KeyCode::Return:
                if (!multiline) return false;
                // Delete selection first if any
                if (hasSelection_) {
                    cursor = editor.remove(minPos(cursor, selectionStart),
                                          maxPos(cursor, selectionStart));
                    hasSelection_ = false;
                }
                editor.insert(cursor, "\n", 1);
                // Move cursor to start of new line (insert doesn't adjust for line split)
                cursor = {0, cursor.fParagraphIndex + 1};
                selectionStart = cursor;
                notifyChange();
                return true;

            case KeyCode::A:
                if (cmdOrCtrl) {
                    // Select all
                    selectionStart = {0, 0};
                    if (editor.lineCount() > 0) {
                        auto lastLine = editor.line(editor.lineCount() - 1);
                        cursor = {lastLine.size, editor.lineCount() - 1};
                    }
                    hasSelection_ = true;
                    return true;
                }
                return false;

            case KeyCode::C:
            case KeyCode::X:
            case KeyCode::V:
                // Clipboard operations - not yet implemented
                return false;

            default:
                return false;
        }

        if (movement != Movement::kNowhere) {
            cursor = editor.move(movement, cursor);
            if (shift) {
                hasSelection_ = true;
            } else {
                selectionStart = cursor;
                hasSelection_ = false;
            }
            return true;
        }

        return false;
    }

    bool handleTextInput(const std::string& utf8) {
        if (utf8.empty()) return false;

        // For single-line, ignore newlines
        std::string filtered = utf8;
        if (!multiline) {
            filtered.erase(std::remove(filtered.begin(), filtered.end(), '\n'), filtered.end());
            filtered.erase(std::remove(filtered.begin(), filtered.end(), '\r'), filtered.end());
            if (filtered.empty()) return false;
        }

        // Delete selection first
        if (hasSelection_) {
            cursor = editor.remove(minPos(cursor, selectionStart),
                                  maxPos(cursor, selectionStart));
            hasSelection_ = false;
        }

        cursor = editor.insert(cursor, filtered.c_str(), filtered.size());
        selectionStart = cursor;
        notifyChange();
        return true;
    }
};

TextInput::TextInput(const Options& options)
    : impl_(std::make_unique<Impl>(options)) {}

TextInput::~TextInput() = default;

TextInput::TextInput(TextInput&&) noexcept = default;
TextInput& TextInput::operator=(TextInput&&) noexcept = default;

std::string TextInput::text() const {
    return impl_->getText();
}

void TextInput::setText(const std::string& text) {
    impl_->setText(text);
}

size_t TextInput::cursorPosition() const {
    // Return linear position (simplified)
    size_t pos = 0;
    for (size_t i = 0; i < impl_->cursor.fParagraphIndex && i < impl_->editor.lineCount(); ++i) {
        pos += impl_->editor.line(i).size + 1; // +1 for newline
    }
    pos += impl_->cursor.fTextByteIndex;
    return pos;
}

void TextInput::setCursorPosition(size_t pos) {
    // Convert linear position to TextPosition
    size_t remaining = pos;
    size_t lineIdx = 0;
    while (lineIdx < impl_->editor.lineCount()) {
        size_t lineLen = impl_->editor.line(lineIdx).size;
        if (remaining <= lineLen) {
            impl_->cursor = {remaining, lineIdx};
            impl_->selectionStart = impl_->cursor;
            impl_->hasSelection_ = false;
            return;
        }
        remaining -= lineLen + 1; // +1 for newline
        lineIdx++;
    }
    // Past end - set to end
    if (impl_->editor.lineCount() > 0) {
        auto lastLine = impl_->editor.line(impl_->editor.lineCount() - 1);
        impl_->cursor = {lastLine.size, impl_->editor.lineCount() - 1};
    } else {
        impl_->cursor = {0, 0};
    }
    impl_->selectionStart = impl_->cursor;
    impl_->hasSelection_ = false;
}

bool TextInput::hasSelection() const {
    return impl_->hasSelection_ && impl_->cursor != impl_->selectionStart;
}

std::string TextInput::selectedText() const {
    if (!hasSelection()) return "";

    auto start = minPos(impl_->cursor, impl_->selectionStart);
    auto end = maxPos(impl_->cursor, impl_->selectionStart);

    size_t size = impl_->editor.copy(start, end, nullptr);
    std::string result(size, '\0');
    impl_->editor.copy(start, end, result.data());
    return result;
}

void TextInput::selectAll() {
    impl_->selectionStart = {0, 0};
    if (impl_->editor.lineCount() > 0) {
        auto lastLine = impl_->editor.line(impl_->editor.lineCount() - 1);
        impl_->cursor = {lastLine.size, impl_->editor.lineCount() - 1};
    }
    impl_->hasSelection_ = true;
}

void TextInput::clearSelection() {
    impl_->selectionStart = impl_->cursor;
    impl_->hasSelection_ = false;
}

bool TextInput::onMouseDown(float x, float y) {
    if (!impl_->focused) return false;
    impl_->cursor = impl_->editor.getPosition(SkIPoint::Make(static_cast<int>(x), static_cast<int>(y)));
    impl_->selectionStart = impl_->cursor;
    impl_->hasSelection_ = false;
    return true;
}

bool TextInput::onMouseDrag(float x, float y) {
    if (!impl_->focused) return false;
    impl_->cursor = impl_->editor.getPosition(SkIPoint::Make(static_cast<int>(x), static_cast<int>(y)));
    impl_->hasSelection_ = true;
    return true;
}

bool TextInput::onMouseUp(float x, float y) {
    (void)x; (void)y;
    return impl_->focused;
}

bool TextInput::onKeyDown(KeyCode key, KeyModifiers mods) {
    if (!impl_->focused) return false;
    return impl_->handleKey(key, mods);
}

bool TextInput::onTextInput(const std::string& utf8) {
    if (!impl_->focused) return false;
    return impl_->handleTextInput(utf8);
}

void TextInput::paint(SkCanvas* canvas) {
    float w = impl_->options.width;
    float lineHeight = impl_->options.fontSize * 1.2f;

    // Check if we need to show placeholder
    std::string txt = text();
    bool showPlaceholder = txt.empty() && !impl_->focused && !impl_->options.placeholder.empty();

    // Calculate height - use placeholder line count if showing placeholder
    float h;
    if (showPlaceholder && impl_->options.multiline) {
        // Count lines in placeholder
        size_t lineCount = 1;
        for (char c : impl_->options.placeholder) {
            if (c == '\n') lineCount++;
        }
        h = lineCount * lineHeight + impl_->options.fontSize * 0.5f;
    } else {
        h = static_cast<float>(impl_->editor.getHeight());
        if (h < impl_->options.fontSize * 1.5f) {
            h = impl_->options.fontSize * 1.5f;
        }
    }
    SkRect bounds = SkRect::MakeWH(w, h);

    // Save canvas state and clip to our bounds
    canvas->save();
    canvas->clipRect(bounds);

    // Draw background
    SkPaint bgPaint;
    bgPaint.setColor(argbToSkColor(impl_->options.backgroundColor));
    canvas->drawRect(bounds, bgPaint);

    // Draw placeholder if needed
    if (showPlaceholder) {
        SkPaint placeholderPaint;
        placeholderPaint.setColor(argbToSkColor(impl_->options.placeholderColor));
        SkFont font = impl_->editor.font();

        // Handle multiline placeholders
        float yPos = impl_->options.fontSize;
        std::string::size_type start = 0;
        std::string::size_type end;
        const std::string& ph = impl_->options.placeholder;

        while ((end = ph.find('\n', start)) != std::string::npos) {
            canvas->drawString(ph.substr(start, end - start).c_str(), 2, yPos, font, placeholderPaint);
            yPos += lineHeight;
            start = end + 1;
        }
        // Draw last line (or only line if no newlines)
        canvas->drawString(ph.substr(start).c_str(), 2, yPos, font, placeholderPaint);

        canvas->restore();
        return;
    }

    // Use editor's paint with our colors (clipped to our bounds)
    Editor::PaintOpts paintOpts;
    paintOpts.fBackgroundColor = argbToSkColor4f(impl_->options.backgroundColor);
    paintOpts.fForegroundColor = argbToSkColor4f(impl_->options.textColor);
    paintOpts.fSelectionColor = argbToSkColor4f(impl_->options.selectionColor);
    paintOpts.fCursorColor = argbToSkColor4f(impl_->options.cursorColor);

    if (impl_->focused) {
        paintOpts.fCursor = impl_->cursor;
        if (impl_->hasSelection_) {
            paintOpts.fSelectionBegin = minPos(impl_->cursor, impl_->selectionStart);
            paintOpts.fSelectionEnd = maxPos(impl_->cursor, impl_->selectionStart);
        }
    }

    impl_->editor.paint(canvas, paintOpts);
    canvas->restore();
}

bool TextInput::isFocused() const {
    return impl_->focused;
}

void TextInput::setFocused(bool focused) {
    bool wasFocused = impl_->focused;
    impl_->focused = focused;

    // When gaining focus with empty text, insert placeholder as editable text
    if (focused && !wasFocused && !impl_->options.placeholder.empty()) {
        if (text().empty()) {
            setText(impl_->options.placeholder);
            // Select all so user can easily replace
            selectAll();
        }
    }
}

void TextInput::setFont(const std::string& family, float size) {
    sk_sp<SkTypeface> typeface;
    if (!family.empty()) {
        typeface = impl_->fontMgr->matchFamilyStyle(family.c_str(), SkFontStyle::Normal());
    }
    if (!typeface) {
        typeface = impl_->fontMgr->matchFamilyStyle("sans-serif", SkFontStyle::Normal());
    }

    SkFont font(typeface, size);
    impl_->editor.setFont(font);
    impl_->options.fontSize = size;
    impl_->options.fontFamily = family;
}

void TextInput::setWidth(float width) {
    impl_->editor.setWidth(static_cast<int>(width));
    impl_->options.width = width;
}

void TextInput::setColors(uint32_t text, uint32_t selection, uint32_t cursor) {
    impl_->options.textColor = text;
    impl_->options.selectionColor = selection;
    impl_->options.cursorColor = cursor;
}

float TextInput::width() const {
    return impl_->options.width;
}

float TextInput::height() const {
    float h = static_cast<float>(impl_->editor.getHeight());
    return std::max(h, impl_->options.fontSize * 1.5f);
}

void TextInput::setOnChange(ChangeCallback callback) {
    impl_->onChange = std::move(callback);
}

} // namespace mgfx
