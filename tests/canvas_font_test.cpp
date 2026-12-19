// fillText() must draw with the typeface that Canvas2D::registerFont() registered
#include <mgfx/mgfx_canvas.h>
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        ++failures;
    }
}

bool registerFile(const char* file, const char* family) {
    std::ifstream in(std::string(MGFX_TEST_FONT_DIR "/") + file, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(in), {}};
    return mgfx::Canvas2D::registerFont(data.data(), data.size(), family);
}

std::vector<uint32_t> render(const char* font) {
    SkBitmap image;
    image.allocN32Pixels(400, 60);
    image.eraseColor(SK_ColorWHITE);
    SkCanvas surface(image);
    mgfx::Canvas2D canvas(&surface);
    canvas.setFillStyle(0xff000000u);
    canvas.setFont(font);
    canvas.fillText("Hamburgefonstiv 123", 10.0f, 40.0f);
    const auto* pixels = image.getAddr32(0, 0);
    return {pixels, pixels + 400 * 60};
}

} // namespace

int main() {
    // Family names that no system font has
    const auto missing = render("32px Mgfx Test Missing");
    const auto generic = render("32px sans-serif");
    const auto system = render("32px Helvetica");
    check(registerFile("Akronim-Regular.ttf", "Mgfx Test A"), "register font A");
    check(registerFile("Inconsolata-Medium.ttf", "Mgfx Test B"), "register font B");
    const auto a = render("32px Mgfx Test A");
    const auto b = render("32px Mgfx Test B");
    check(a != missing, "registered font A is drawn");
    check(b != missing, "registered font B is drawn");
    check(a != b, "registered fonts are distinct");
    check(render("32px Mgfx Test Missing") == missing, "unknown families are unaffected");
    check(render("32px sans-serif") == generic, "generic family is unaffected");
    check(render("32px Helvetica") == system, "system family is unaffected");

    check(render("32px mgfx test a") == a, "family name is case-insensitive");
    check(render("32px 'Mgfx Test A', sans-serif") == a, "quoted fallback list uses first family");
    check(render("bold italic 32px Mgfx Test A") == a, "style keywords are ignored");

    check(registerFile("Inconsolata-Medium.ttf", "Mgfx Test A"), "replace font A");
    check(render("32px Mgfx Test A") == b, "re-registering replaces the typeface");
    return failures ? 1 : 0;
}
