#include "mgfx_fonts.h"

#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkTypeface.h"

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
#include <mutex>

namespace mgfx {

namespace {

// Get the platform-specific font manager (cached)
sk_sp<SkFontMgr> getFontManager() {
    static sk_sp<SkFontMgr> fontMgr = []() -> sk_sp<SkFontMgr> {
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
    }();
    return fontMgr;
}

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
