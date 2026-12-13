#pragma once

#include "loom/Math.hpp"

namespace loom {

/// Colours and metrics. Metrics are logical pixels; the Context multiplies them by its DPI
/// scale (see Context::px). Change fields freely between frames.
struct Style {
    // --- Colours -----------------------------------------------------------------------------
    Color windowBg = Color::hex(0x24262B);
    Color titleBg = Color::hex(0x1B1C20);
    Color titleBgActive = Color::hex(0x2D3A55);
    Color border = Color::hex(0x3A3D45);
    Color shadow = Color::hex(0x000000, 90);
    Color text = Color::hex(0xE4E6EB);
    Color textDim = Color::hex(0x979CA6);     ///< WCAG AA (4.5:1) on windowBg, popupBg and header
    Color frame = Color::hex(0x17181B);        ///< input fields, slider tracks
    Color frameHover = Color::hex(0x1E2024);
    Color button = Color::hex(0x3B3F48);
    Color buttonHover = Color::hex(0x484D58);
    Color buttonActive = Color::hex(0x2F5BB7);
    Color accent = Color::hex(0x4D84F0);       ///< checks, slider grabs, focus, selection
    Color accentHover = Color::hex(0x6A99F5);
    Color onAccent = Color::hex(0xFFFFFF);     ///< marks drawn on accent (check, radio dot, knob)
    Color selection = Color::hex(0x4D84F0, 90); ///< selected text / rows
    Color header = Color::hex(0x30333A);       ///< collapsing headers, tabs
    Color headerHover = Color::hex(0x3A3E47);
    Color scrollbar = Color::hex(0x4A4E57);
    Color scrollbarHover = Color::hex(0x5D626D);
    Color popupBg = Color::hex(0x2A2C32);
    Color separator = Color::hex(0x3A3D45);
    Color modalDim = Color::hex(0x000000, 110); ///< drawn over everything behind a modal
    Color tableStripe = Color::hex(0xFFFFFF, 8); ///< every other table row
    Color axisX = Color::hex(0xD9534F);         ///< vector field component markers
    Color axisY = Color::hex(0x5CB85C);
    Color axisZ = Color::hex(0x4D84F0);

    // --- Metrics (logical pixels) --------------------------------------------------------------
    Vec2 windowPadding{10, 8};
    Vec2 framePadding{8, 4};   ///< inside buttons and fields
    Vec2 itemSpacing{8, 6};
    float indent = 18.0f;
    float rounding = 4.0f;     ///< widgets
    float windowRounding = 6.0f;
    float scrollbarWidth = 10.0f;
    float grabWidth = 12.0f;   ///< slider handle
    float borderWidth = 1.0f;
    float frameBorderWidth = 0.0f; ///< > 0 outlines buttons, sliders, fields and combos (high contrast)
    float labelRatio = 0.38f;  ///< share of the width given to a labelled widget's label column
    float minWindowSize = 80.0f;
    float tooltipDelay = 0.5f; ///< seconds
    float disabledAlpha = 0.45f; ///< opacity of widgets inside beginDisabled()
};

// --- Themes -------------------------------------------------------------------------------------
/// The default dark palette (the same as a default-constructed Style).
[[nodiscard]] Style darkStyle();
/// A light palette.
[[nodiscard]] Style lightStyle();
/// Black background, white text, yellow accent and visible borders, for low vision and
/// bright rooms. Text and frames meet WCAG AA contrast.
[[nodiscard]] Style highContrastStyle();
/// `style` with its accent family (accent, hover, active button, selection, active title bar,
/// the light-on-accent marks) derived from one colour. Metrics are kept.
[[nodiscard]] Style withAccent(Style style, Color accent);

} // namespace loom
