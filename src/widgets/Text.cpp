// Text: labels, wrapped text, separators.

#include "loom/widgets/Text.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Text ---------------------------------------------------------------------------------------

void textColored(Context& ctx, Color color, std::string_view s) {
    Font& font = ctx.font();
    std::size_t start = 0;
    const bool multiLine = s.find('\n') != std::string_view::npos;
    while (start <= s.size()) {
        const std::size_t end = std::min(s.find('\n', start), s.size());
        const std::string_view line = s.substr(start, end - start);
        const float w = font.measure(line);
        const Rect r = ctx.allocate({w > 0.0f ? w : 1.0f, multiLine ? font.lineHeight() : ctx.frameHeight()});
        ctx.drawList().textInRect(font, r, color, line);
        ctx.setLastItem(0, r, ctx.isMouseOver(r));
        if (end >= s.size()) break;
        start = end + 1;
    }
}

void text(Context& ctx, std::string_view s) { textColored(ctx, ctx.style().text, s); }
void textDim(Context& ctx, std::string_view s) { textColored(ctx, ctx.style().textDim, s); }

void textWrapped(Context& ctx, std::string_view s) {
    Font& font = ctx.font();
    const float maxW = std::max(ctx.availableRegion().width(), font.size());
    std::size_t start = 0;
    while (start < s.size()) {
        // Greedy: take words while they fit; hard breaks on '\n'; split words longer than a line.
        std::size_t end = start, lastFit = start;
        while (end < s.size() && s[end] != '\n') {
            std::size_t next = end;
            while (next < s.size() && s[next] == ' ') ++next;
            while (next < s.size() && s[next] != ' ' && s[next] != '\n') ++next;
            if (font.measure(s.substr(start, next - start)) > maxW) break;
            lastFit = next;
            end = next;
        }
        if (lastFit == start) { // a single word wider than the line: cut it by characters
            lastFit = utf8::next(s, start);
            while (lastFit < s.size() && s[lastFit] != '\n' &&
                   font.measure(s.substr(start, utf8::next(s, lastFit) - start)) <= maxW)
                lastFit = utf8::next(s, lastFit);
        }
        const std::string_view line = s.substr(start, lastFit - start);
        const Rect r = ctx.allocate({0.0f, font.lineHeight()});
        ctx.drawList().text(font, r.min, ctx.style().text, line);
        start = lastFit;
        while (start < s.size() && s[start] == ' ') ++start;
        if (start < s.size() && s[start] == '\n') ++start;
    }
}

void labelValue(Context& ctx, std::string_view label, std::string_view value) {
    const Labeled l = labeled(ctx, label);
    ctx.drawList().textInRect(ctx.font(), l.control, ctx.style().textDim, value);
    ctx.reportContentWidth(ctx.font().measure(value) / std::max(0.05f, 1.0f - ctx.style().labelRatio));
}

void separator(Context& ctx) {
    const Rect r = ctx.allocate({0.0f, ctx.px(5.0f)});
    const float y = std::floor(r.center().y) + 0.5f;
    ctx.drawList().line({r.min.x, y}, {r.max.x, y}, ctx.style().separator, ctx.px(1.0f));
}

void separatorText(Context& ctx, std::string_view s) {
    const Rect r = ctx.allocate();
    const float w = ctx.font().measure(s);
    ctx.drawList().textInRect(ctx.font(), r, ctx.style().textDim, s);
    const float y = std::floor(r.center().y) + 0.5f;
    const float x = r.min.x + w + pad(ctx);
    if (x < r.max.x) ctx.drawList().line({x, y}, {r.max.x, y}, ctx.style().separator, ctx.px(1.0f));
    ctx.reportContentWidth(w + pad(ctx) * 4.0f);
}

} // namespace loom
