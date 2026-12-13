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
#include <iterator>
#include <string_view>
#include <system_error>
#include <vector>
#elif defined(__linux__)
#include "include/core/SkFontScanner.h"
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"
#endif
#include "include/ports/SkFontMgr_empty.h"

#include <algorithm>
#include <mutex>

namespace mgfx {

#if defined(__EMSCRIPTEN__)
namespace {

// Whether a character is drawn as an emoji when the text does not say which
// way to draw it: Emoji_Presentation in Unicode's emoji-data.txt, which is
// these below U+1F000 and, of the characters that fonts have, all from there
// up. A digit, # or * is only asked for as an emoji where it starts a keycap.
bool isEmojiByDefault(SkUnichar character) {
    static constexpr struct { SkUnichar first, last; } ranges[] = {
        {0x231A, 0x231B}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE},
        {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
        {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4},
        {0x26EA, 0x26EA}, {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD},
        {0x2705, 0x2705}, {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E},
        {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27B0, 0x27B0}, {0x27BF, 0x27BF},
        {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55},
    };
    if (character >= 0x1F000 || character < 0x80) return true;
    return std::any_of(std::begin(ranges), std::end(ranges), [character](const auto& range) {
        return character >= range.first && character <= range.last;
    });
}

// A system font manager answers a request without a family name with its
// default font, and a request for a character with a font that has it;
// SkFontMgr_New_Custom_Data answers both with nothing. This gives the default
// family, so matchFamilyStyle(nullptr, style) works on the web too, and looks
// through the embedded fonts for a character, which is how text layout finds
// a symbol or an emoji that the font in use lacks.
class WebFontMgr final : public SkFontMgr {
public:
    WebFontMgr(sk_sp<SkFontMgr> fonts, std::vector<SkString> emojiFamilies)
        : fonts_(std::move(fonts)), emojiFamilies_(std::move(emojiFamilies)) {}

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
        // Text layout asks for any character that can be an emoji with the
        // script of emoji (Zsye) among the languages. The ones that are an
        // emoji by default are the emoji fonts'. The others are symbols first
        // (a triangle, a heart, a warning sign), which the symbol font draws
        // as symbols and an emoji font as pictures.
        for (int i = 0; i < bcp47Count && isEmojiByDefault(character); ++i) {
            if (!bcp47[i] || std::string_view(bcp47[i]).find("Zsye") == std::string_view::npos) continue;
            for (const SkString& family : emojiFamilies_) {
                if (auto typeface = faceWithCharacter(fonts_->matchFamily(family.c_str()), style, character)) {
                    return typeface;
                }
            }
            break;
        }
        // The family asked for, then the others in the order they were
        // loaded: the default faces, the fallback ones, the emoji ones
        if (familyName) {
            if (auto typeface = faceWithCharacter(fonts_->matchFamily(familyName), style, character)) {
                return typeface;
            }
        }
        for (int i = 0; i < fonts_->countFamilies(); ++i) {
            if (auto typeface = faceWithCharacter(fonts_->createStyleSet(i), style, character)) {
                return typeface;
            }
        }
        return nullptr;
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
    // The face of a family that has a character: the one nearest the style
    // if it does, or else any of the others
    static sk_sp<SkTypeface> faceWithCharacter(const sk_sp<SkFontStyleSet>& family,
                                               const SkFontStyle& style, SkUnichar character) {
        if (!family) return nullptr;
        if (auto typeface = family->matchStyle(style);
            typeface && typeface->unicharToGlyph(character) != 0) {
            return typeface;
        }
        for (int i = 0; i < family->count(); ++i) {
            if (auto typeface = family->createTypeface(i);
                typeface && typeface->unicharToGlyph(character) != 0) {
                return typeface;
            }
        }
        return nullptr;
    }

    sk_sp<SkFontMgr> fonts_;
    std::vector<SkString> emojiFamilies_;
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
#elif defined(__linux__)
        // System fonts through Fontconfig (without it no text is drawn at all)
        if (auto mgr = SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType())) {
            return mgr;
        }
        return SkFontMgr_New_Custom_Empty();
#elif defined(__EMSCRIPTEN__)
        // A page has no system fonts to enumerate. The default faces are
        // embedded in the module's filesystem at link time (see MGFX_WEB_FONTS
        // in CMakeLists.txt); the first one, by name, is the default family.
        // After them come the faces that are there for the characters they
        // lack (MGFX_WEB_FALLBACK_FONTS), then the emoji ones
        // (MGFX_WEB_EMOJI_FONTS).
        std::vector<sk_sp<SkData>> fonts;
        auto load = [&fonts](const char* directory) {
            std::vector<std::filesystem::path> files;
            std::error_code ec;
            for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
                if (entry.is_regular_file()) files.push_back(entry.path());
            }
            std::sort(files.begin(), files.end());
            for (const auto& file : files) {
                if (auto data = SkData::MakeFromFileName(file.c_str())) fonts.push_back(std::move(data));
            }
        };
        load("/mgfx/fonts");
        load("/mgfx/fonts/fallback");
        const size_t firstEmojiFont = fonts.size();
        load("/mgfx/fonts/emoji");
        if (fonts.empty()) {
            return SkFontMgr_New_Custom_Empty();
        }
        auto manager = SkFontMgr_New_Custom_Data(SkSpan<sk_sp<SkData>>(fonts.data(), fonts.size()));
        std::vector<SkString> emojiFamilies;
        for (size_t i = firstEmojiFont; i < fonts.size(); ++i) {
            if (auto typeface = manager->makeFromData(fonts[i])) {
                SkString family;
                typeface->getFamilyName(&family);
                emojiFamilies.push_back(std::move(family));
            }
        }
        return sk_make_sp<WebFontMgr>(std::move(manager), std::move(emojiFamilies));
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
