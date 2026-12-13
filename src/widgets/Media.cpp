// Media and overlays: images, tooltips.

#include "loom/widgets/Media.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Media & overlays -------------------------------------------------------------------------------

void image(Context& ctx, TextureId texture, Vec2 size, Vec2 uv0, Vec2 uv1) {
    const Rect r = ctx.allocate(size);
    ctx.drawList().image(r, texture, uv0, uv1);
    ctx.setLastItem(0, r, ctx.isMouseOver(r));
}

void tooltip(Context& ctx, std::string_view s) {
    if (!ctx.isItemHovered() || ctx.activeId() != 0 || ctx.itemHoverTime() < ctx.style().tooltipDelay) return;
    ctx.beginTooltip();
    std::size_t start = 0;
    while (start <= s.size()) {
        const std::size_t end = std::min(s.find('\n', start), s.size());
        const std::string_view line = s.substr(start, end - start);
        const float w = ctx.font().measure(line);
        const Rect r = ctx.allocate({std::max(w, 1.0f), ctx.font().lineHeight()});
        ctx.drawList().text(ctx.font(), r.min, ctx.style().text, line);
        if (end >= s.size()) break;
        start = end + 1;
    }
    ctx.endTooltip();
}

} // namespace loom
