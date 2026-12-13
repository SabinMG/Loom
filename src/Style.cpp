#include "loom/Style.hpp"

#include <cmath>

namespace loom {

namespace {
/// Relative luminance (WCAG), 0..1.
float luminance(Color c) {
    auto lin = [](std::uint8_t v) {
        const float f = static_cast<float>(v) / 255.0f;
        return f <= 0.04045f ? f / 12.92f : std::pow((f + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126f * lin(c.r) + 0.7152f * lin(c.g) + 0.0722f * lin(c.b);
}
} // namespace

Style darkStyle() { return Style{}; }

Style lightStyle() {
    Style s;
    s.windowBg = Color::hex(0xF3F4F6);
    s.titleBg = Color::hex(0xDDE0E5);
    s.titleBgActive = Color::hex(0xC5D5F5);
    s.border = Color::hex(0xC4C8CF);
    s.shadow = Color::hex(0x000000, 40);
    s.text = Color::hex(0x1E2025);
    s.textDim = Color::hex(0x5E646F);
    s.frame = Color::hex(0xFFFFFF);
    s.frameHover = Color::hex(0xF7F9FC);
    s.button = Color::hex(0xDDE0E5);
    s.buttonHover = Color::hex(0xCDD2DA);
    s.buttonActive = Color::hex(0x3E74E0);
    s.accent = Color::hex(0x3E74E0);
    s.accentHover = Color::hex(0x5A8AEA);
    s.selection = Color::hex(0x3E74E0, 70);
    s.header = Color::hex(0xE3E6EB);
    s.headerHover = Color::hex(0xD4D9E0);
    s.scrollbar = Color::hex(0xB9BEC6);
    s.scrollbarHover = Color::hex(0x9EA4AE);
    s.popupBg = Color::hex(0xFFFFFF);
    s.separator = Color::hex(0xCDD1D8);
    s.modalDim = Color::hex(0x000000, 70);
    s.tableStripe = Color::hex(0x000000, 10);
    return s;
}

Style highContrastStyle() {
    Style s;
    s.windowBg = Color::hex(0x000000);
    s.titleBg = Color::hex(0x000000);
    s.titleBgActive = Color::hex(0x1A1A1A);
    s.border = Color::hex(0xFFFFFF);
    s.shadow = Color::hex(0x000000, 0);
    s.text = Color::hex(0xFFFFFF);
    s.textDim = Color::hex(0xD0D0D0);
    s.frame = Color::hex(0x000000);
    s.frameHover = Color::hex(0x1F1F1F);
    s.button = Color::hex(0x262626);
    s.buttonHover = Color::hex(0x404040);
    s.header = Color::hex(0x262626);
    s.headerHover = Color::hex(0x404040);
    s.scrollbar = Color::hex(0xBFBFBF);
    s.scrollbarHover = Color::hex(0xFFFFFF);
    s.popupBg = Color::hex(0x000000);
    s.separator = Color::hex(0xFFFFFF);
    s.modalDim = Color::hex(0x000000, 170);
    s.tableStripe = Color::hex(0xFFFFFF, 24);
    s.borderWidth = 2.0f;
    s.frameBorderWidth = 1.0f;
    s = withAccent(s, Color::hex(0xFFD400));
    s.selection = Color::hex(0xFFD400, 110);
    return s;
}

Style withAccent(Style s, Color accent) {
    const Color white = Color::hex(0xFFFFFF), black = Color::hex(0x000000);
    const bool light = luminance(accent) > 0.45f; // light accents carry dark marks
    s.accent = accent;
    s.accentHover = Color::lerp(accent, light ? black : white, 0.18f);
    s.buttonActive = Color::lerp(accent, black, 0.18f);
    s.onAccent = light ? black : white;
    s.selection = accent.withAlpha(luminance(s.windowBg) > 0.5f ? 70 : 90);
    s.titleBgActive = Color::lerp(s.titleBg, accent, 0.25f);
    return s;
}

} // namespace loom
