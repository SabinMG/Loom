#pragma once
// App layout: splitters and fixed-rect panels.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- App layout -----------------------------------------------------------------------------
enum class Axis : std::uint8_t { X, Y };

/// A draggable bar that resizes a neighbouring area. Dragging along `axis` changes `size`
/// (pixels), clamped to [min, max]; `invert` makes the size grow the other way (right / bottom
/// panels). Returns true while dragging.
bool splitter(Context& ctx, std::string_view id, Rect bar, Axis axis, float& size, float min, float max, bool invert = false);

struct PanelOptions {
    Color background{0, 0, 0, 0}; ///< alpha 0 = Style::windowBg
    bool header = true;           ///< draw the title strip
};
/// A fixed-rect area inside a window: optional title strip, then a scrolling body with its own
/// layout column. Use it to build app layouts (side bars, inspectors, consoles) inside one
/// full-screen window. Always returns true.
bool beginPanel(Context& ctx, std::string_view title, Rect rect, const PanelOptions& options = {});
void endPanel(Context& ctx);

} // namespace loom
