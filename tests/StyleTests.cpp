// Phase 3: style stack, themes, font merging.

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "Harness.hpp"

using namespace loom;

// ---- Style stack ------------------------------------------------------------------------------

TEST_CASE("pushStyle and popStyle restore the whole style") {
    Harness h;
    const Color before = h.ctx->style().accent;
    const float rounding = h.ctx->style().rounding;
    h.windowFrame([&](Context& c) {
        c.pushStyle();
        c.style().accent = Color::hex(0xFF0000);
        c.style().rounding = 0.0f;
        c.pushStyle(&Style::accent, Color::hex(0x00FF00)); // nested, one field
        CHECK(c.style().accent == Color::hex(0x00FF00));
        CHECK(c.style().rounding == 0.0f);
        c.popStyle();
        CHECK(c.style().accent == Color::hex(0xFF0000));
        c.popStyle();
        CHECK(c.style().accent == before);
        CHECK(c.style().rounding == rounding);
    });
}

TEST_CASE("the scoped style restores at the end of the block") {
    Harness h;
    const Color before = h.ctx->style().text;
    h.windowFrame([&](Context& c) {
        {
            scoped::PushStyle red{c, &Style::text, Color::hex(0xFF0000)};
            text(c, "red");
            CHECK(c.style().text == Color::hex(0xFF0000));
        }
        CHECK(c.style().text == before);
    });
}

TEST_CASE("a style left pushed is reported and restored at endFrame") {
    Harness h;
    std::vector<std::string> errors;
    h.ctx->setErrorHandler([&](std::string_view m) { errors.emplace_back(m); });
    const Color before = h.ctx->style().accent;
    h.windowFrame([](Context& c) { c.pushStyle(&Style::accent, Color::hex(0x123456)); });
    REQUIRE(!errors.empty());
    CHECK(errors.front().find("pushStyle") != std::string::npos);
    CHECK(h.ctx->style().accent == before);
}

TEST_CASE("pushed colours reach the draw data") {
    Harness h;
    const Color mark{250, 7, 9, 255};
    const DrawData& d = h.windowFrame([&](Context& c) {
        c.pushStyle(&Style::button, mark);
        button(c, "Tinted");
        c.popStyle();
    });
    bool found = false;
    for (const DrawList* list : d.lists)
        for (const Vertex& v : list->vertices()) found |= v.color.r == 250 && v.color.g == 7 && v.color.b == 9;
    CHECK(found);
}

// ---- Themes -------------------------------------------------------------------------------------

namespace {
double contrast(Color a, Color b) {
    auto lin = [](std::uint8_t v) {
        const double f = v / 255.0;
        return f <= 0.04045 ? f / 12.92 : std::pow((f + 0.055) / 1.055, 2.4);
    };
    auto lum = [&](Color c) { return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b); };
    const double la = lum(a), lb = lum(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
} // namespace

TEST_CASE("themes keep body text readable") {
    for (const Style& s : {darkStyle(), lightStyle(), highContrastStyle()}) {
        CHECK(contrast(s.text, s.windowBg) >= 7.0);   // WCAG AAA for body text
        CHECK(contrast(s.text, s.frame) >= 7.0);
        CHECK(contrast(s.textDim, s.windowBg) >= 4.5); // WCAG AA
        CHECK(contrast(s.textDim, s.popupBg) >= 4.5);  // menu shortcuts
        CHECK(contrast(s.textDim, s.header) >= 4.5);
        CHECK(contrast(s.onAccent, s.accent) >= 3.0);  // marks on accent (check, radio dot)
    }
    CHECK(contrast(highContrastStyle().text, highContrastStyle().windowBg) >= 20.0);
}

TEST_CASE("withAccent derives the accent family and picks readable marks") {
    const Style dark = withAccent(darkStyle(), Color::hex(0x22AA55));
    CHECK(dark.accent == Color::hex(0x22AA55));
    CHECK(dark.accentHover != dark.accent);
    CHECK(dark.buttonActive != dark.accent);
    CHECK(dark.selection.r == 0x22);
    CHECK(dark.rounding == darkStyle().rounding); // metrics untouched
    const Style yellow = withAccent(darkStyle(), Color::hex(0xFFD400));
    CHECK(yellow.onAccent == Color::hex(0x000000)); // dark marks on a light accent
    CHECK(withAccent(darkStyle(), Color::hex(0x1F3FAF)).onAccent == Color::hex(0xFFFFFF));
}

// ---- Font merging -------------------------------------------------------------------------------

namespace {
const std::filesystem::path kDejaVu = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
constexpr char32_t kSnowman = 0x2603; // in DejaVu Sans, not in Inter
} // namespace

TEST_CASE("merging rejects bad input") {
    FontAtlas atlas;
    Font* f = atlas.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
    REQUIRE(f);
    CHECK_FALSE(atlas.mergeFontFromFile(*f, "/no/such/font.ttf"));
    CHECK_FALSE(atlas.lastError().empty());
    const std::vector<std::uint8_t> junk(64, 7);
    CHECK_FALSE(atlas.mergeFontFromMemory(*f, junk));
    CHECK_FALSE(atlas.mergeFontFromFile(*f, LOOM_TEST_FONT_DIR "/Inter-SemiBold.ttf", {.first = 10, .last = 5}));
    FontAtlas other;
    CHECK_FALSE(other.mergeFontFromFile(*f, LOOM_TEST_FONT_DIR "/Inter-SemiBold.ttf"));
}

TEST_CASE("the main font wins for code points it has") {
    FontAtlas atlas;
    Font* regular = atlas.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
    REQUIRE(regular);
    const float before = regular->measure("Width 0123");
    REQUIRE(atlas.mergeFontFromFile(*regular, LOOM_TEST_FONT_DIR "/Inter-SemiBold.ttf", {.sizeScale = 2.0f}));
    CHECK(regular->measure("Width 0123") == doctest::Approx(before));
}

TEST_CASE("a merged font supplies missing code points with its size and offset") {
    if (!std::filesystem::exists(kDejaVu)) {
        MESSAGE("DejaVu Sans not installed; skipping");
        return;
    }
    FontAtlas atlas;
    Font* f = atlas.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
    REQUIRE(f);
    const Glyph missing = f->glyph(kSnowman); // falls back to U+FFFD or '?'
    REQUIRE(atlas.mergeFontFromFile(*f, kDejaVu, {.first = 0x2600, .last = 0x26FF}));
    const Glyph snow = f->glyph(kSnowman);
    CHECK(snow.visible);
    CHECK(snow.advance != doctest::Approx(missing.advance));

    FontAtlas atlas2;
    Font* big = atlas2.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
    REQUIRE(atlas2.mergeFontFromFile(*big, kDejaVu, {.first = 0x2600, .last = 0x26FF, .sizeScale = 2.0f, .offset = {0, 3}}));
    const Glyph bigSnow = big->glyph(kSnowman);
    CHECK(bigSnow.advance == doctest::Approx(snow.advance * 2.0f).epsilon(0.05));
    CHECK(bigSnow.quad.max.y > snow.quad.max.y + 2.0f);

    // Outside the range: not taken from the merged font.
    FontAtlas atlas3;
    Font* ranged = atlas3.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
    REQUIRE(atlas3.mergeFontFromFile(*ranged, kDejaVu, {.first = 0x2700, .last = 0x27FF}));
    CHECK(ranged->glyph(kSnowman).advance == doctest::Approx(missing.advance));
}

TEST_CASE("merged glyphs survive a DPI change") {
    if (!std::filesystem::exists(kDejaVu)) return;
    FontAtlas atlas;
    Font* f = atlas.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
    REQUIRE(atlas.mergeFontFromFile(*f, kDejaVu));
    const float a1 = f->glyph(kSnowman).advance;
    atlas.setScale(2.0f);
    CHECK(f->glyph(kSnowman).advance == doctest::Approx(a1 * 2.0f).epsilon(0.05));
}
