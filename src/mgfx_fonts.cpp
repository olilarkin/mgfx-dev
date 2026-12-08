#include "mgfx_fonts.h"

#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkTypeface.h"

// Platform-specific font manager
#if defined(__APPLE__)
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__EMSCRIPTEN__)
#include "include/core/SkData.h"
#include "include/core/SkSpan.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkStream.h"
#include "include/core/SkString.h"
#include "include/ports/SkFontMgr_data.h"
#include <filesystem>
#include <system_error>
#elif defined(__linux__)
// Linux: Use empty font manager to avoid Fontconfig ABI compatibility issues
#endif
#include "include/ports/SkFontMgr_empty.h"

#include <algorithm>
#include <mutex>

namespace mgfx {

#if defined(__EMSCRIPTEN__)
namespace {

// A system font manager answers a request without a family name with its
// default font; SkFontMgr_New_Custom_Data answers it with nothing. This gives
// the default family, so matchFamilyStyle(nullptr, style) works on the web too.
class WebFontMgr final : public SkFontMgr {
public:
    explicit WebFontMgr(sk_sp<SkFontMgr> fonts) : fonts_(std::move(fonts)) {}

protected:
    int onCountFamilies() const override { return fonts_->countFamilies(); }
    void onGetFamilyName(int index, SkString* familyName) const override {
        fonts_->getFamilyName(index, familyName);
    }
    sk_sp<SkFontStyleSet> onCreateStyleSet(int index) const override {
        return fonts_->createStyleSet(index);
    }
    sk_sp<SkFontStyleSet> onMatchFamily(const char familyName[]) const override {
        if (!familyName) {
            SkString defaultFamily;
            if (auto typeface = fonts_->legacyMakeTypeface(nullptr, SkFontStyle::Normal())) {
                typeface->getFamilyName(&defaultFamily);
            }
            return fonts_->matchFamily(defaultFamily.c_str());
        }
        return fonts_->matchFamily(familyName);
    }
    sk_sp<SkTypeface> onMatchFamilyStyle(const char familyName[],
                                         const SkFontStyle& style) const override {
        if (!familyName) return fonts_->legacyMakeTypeface(nullptr, style);
        return fonts_->matchFamilyStyle(familyName, style);
    }
    sk_sp<SkTypeface> onMatchFamilyStyleCharacter(const char familyName[], const SkFontStyle& style,
                                                  const char* bcp47[], int bcp47Count,
                                                  SkUnichar character) const override {
        return fonts_->matchFamilyStyleCharacter(familyName, style, bcp47, bcp47Count, character);
    }
    sk_sp<SkTypeface> onMakeFromData(sk_sp<SkData> data, int ttcIndex) const override {
        return fonts_->makeFromData(std::move(data), ttcIndex);
    }
    sk_sp<SkTypeface> onMakeFromStreamIndex(std::unique_ptr<SkStreamAsset> stream,
                                            int ttcIndex) const override {
        return fonts_->makeFromStream(std::move(stream), ttcIndex);
    }
    sk_sp<SkTypeface> onMakeFromStreamArgs(std::unique_ptr<SkStreamAsset> stream,
                                           const SkFontArguments& args) const override {
        return fonts_->makeFromStream(std::move(stream), args);
    }
    sk_sp<SkTypeface> onMakeFromFile(const char path[], int ttcIndex) const override {
        return fonts_->makeFromFile(path, ttcIndex);
    }
    sk_sp<SkTypeface> onLegacyMakeTypeface(const char familyName[], SkFontStyle style) const override {
        return fonts_->legacyMakeTypeface(familyName, style);
    }

private:
    sk_sp<SkFontMgr> fonts_;
};

}  // namespace
#endif

// Get the platform-specific font manager (cached singleton)
sk_sp<SkFontMgr> getFontManager() {
    static sk_sp<SkFontMgr> fontMgr = []() -> sk_sp<SkFontMgr> {
#if defined(__APPLE__)
        return SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
        return SkFontMgr_New_DirectWrite();
#elif defined(__EMSCRIPTEN__)
        // A page has no system fonts to enumerate. The default faces are
        // embedded in the module's filesystem at link time (see MGFX_WEB_FONTS
        // in CMakeLists.txt); the first one, by name, is the default family.
        std::vector<std::filesystem::path> files;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator("/mgfx/fonts", ec)) {
            if (entry.is_regular_file()) files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        std::vector<sk_sp<SkData>> fonts;
        for (const auto& file : files) {
            if (auto data = SkData::MakeFromFileName(file.c_str())) fonts.push_back(std::move(data));
        }
        if (fonts.empty()) {
            return SkFontMgr_New_Custom_Empty();
        }
        return sk_make_sp<WebFontMgr>(
            SkFontMgr_New_Custom_Data(SkSpan<sk_sp<SkData>>(fonts.data(), fonts.size())));
#else
        return SkFontMgr_New_Custom_Empty();
#endif
    }();
    return fontMgr;
}

namespace {

// Convert SkFontStyle weight to integer (100-900)
int weightToInt(SkFontStyle::Weight weight) {
    return static_cast<int>(weight);
}

// Convert SkFontStyle width to integer (1-9)
int widthToInt(SkFontStyle::Width width) {
    return static_cast<int>(width);
}

// Generate a human-readable style name from SkFontStyle
std::string styleToName(const SkFontStyle& style) {
    std::string name;

    // Weight names
    int weight = style.weight();
    if (weight <= 100) name = "Thin";
    else if (weight <= 200) name = "ExtraLight";
    else if (weight <= 300) name = "Light";
    else if (weight <= 400) name = "Regular";
    else if (weight <= 500) name = "Medium";
    else if (weight <= 600) name = "SemiBold";
    else if (weight <= 700) name = "Bold";
    else if (weight <= 800) name = "ExtraBold";
    else name = "Black";

    // Italic suffix
    if (style.slant() != SkFontStyle::kUpright_Slant) {
        if (name == "Regular") {
            name = "Italic";
        } else {
            name += " Italic";
        }
    }

    return name;
}

} // namespace

std::vector<std::string> enumerateFontFamilies() {
    std::vector<std::string> families;

    auto fontMgr = getFontManager();
    if (!fontMgr) {
        return families;
    }

    int count = fontMgr->countFamilies();
    families.reserve(count);

    for (int i = 0; i < count; ++i) {
        SkString familyName;
        fontMgr->getFamilyName(i, &familyName);
        if (familyName.size() > 0) {
            families.emplace_back(familyName.c_str());
        }
    }

    // Sort alphabetically (case-insensitive)
    std::sort(families.begin(), families.end(), [](const std::string& a, const std::string& b) {
        return std::lexicographical_compare(
            a.begin(), a.end(),
            b.begin(), b.end(),
            [](char ca, char cb) {
                return std::tolower(static_cast<unsigned char>(ca)) <
                       std::tolower(static_cast<unsigned char>(cb));
            }
        );
    });

    return families;
}

std::vector<FontStyle> getFontStyles(const std::string& family) {
    std::vector<FontStyle> styles;

    auto fontMgr = getFontManager();
    if (!fontMgr) {
        return styles;
    }

    sk_sp<SkFontStyleSet> styleSet(fontMgr->matchFamily(family.c_str()));
    if (!styleSet) {
        return styles;
    }

    int count = styleSet->count();
    styles.reserve(count);

    for (int i = 0; i < count; ++i) {
        SkFontStyle skStyle;
        SkString styleName;
        styleSet->getStyle(i, &skStyle, &styleName);

        FontStyle fs;
        // Prefer the font's own style name if available
        if (styleName.size() > 0) {
            fs.name = styleName.c_str();
        } else {
            fs.name = styleToName(skStyle);
        }
        fs.weight = weightToInt(static_cast<SkFontStyle::Weight>(skStyle.weight()));
        fs.width = widthToInt(static_cast<SkFontStyle::Width>(skStyle.width()));
        fs.italic = (skStyle.slant() != SkFontStyle::kUpright_Slant);

        styles.push_back(std::move(fs));
    }

    // Sort by weight, then by italic
    std::sort(styles.begin(), styles.end(), [](const FontStyle& a, const FontStyle& b) {
        if (a.weight != b.weight) return a.weight < b.weight;
        return !a.italic && b.italic; // Non-italic before italic
    });

    return styles;
}

} // namespace mgfx
