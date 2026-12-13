#pragma once
// Media and overlays: images, tooltips.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Media & overlays -----------------------------------------------------------------------
/// `size` in physical pixels; size.x <= 0 fills the available width.
void image(Context& ctx, TextureId texture, Vec2 size, Vec2 uv0 = {0, 0}, Vec2 uv1 = {1, 1});
/// Shows `text` near the mouse after the last item is hovered for Style::tooltipDelay.
void tooltip(Context& ctx, std::string_view text);

} // namespace loom
