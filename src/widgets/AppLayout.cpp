// App layout: splitters and fixed-rect panels.

#include "loom/widgets/AppLayout.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- App layout ----------------------------------------------------------------------------------

bool splitter(Context& ctx, std::string_view idLabel, Rect bar, Axis axis, float& size, float min, float max, bool invert) {
    struct SplitDrag {
        float startSize = 0.0f;
        float startMouse = 0.0f;
    };
    const Id id = ctx.makeId(idLabel);
    const Interaction in = ctx.interact(id, bar, InteractNoNav);
    SplitDrag& d = ctx.state<SplitDrag>(id);
    const float mouse = axis == Axis::X ? ctx.input().mousePos.x : ctx.input().mousePos.y;
    if (in.pressed) {
        d.startSize = size;
        d.startMouse = mouse;
    }
    if (in.held) {
        const float delta = (mouse - d.startMouse) * (invert ? -1.0f : 1.0f);
        size = std::clamp(d.startSize + delta, min, std::max(min, max));
    }
    if (in.hovered || in.held) {
        ctx.setCursor(axis == Axis::X ? Cursor::ResizeH : Cursor::ResizeV);
        ctx.drawList().rectFilled(bar, ctx.style().accent.fade(in.held ? 0.9f : 0.5f));
    }
    return in.held;
}

bool beginPanel(Context& ctx, std::string_view title, Rect rect, const PanelOptions& opt) {
    const Style& st = ctx.style();
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(rect, opt.background.a ? opt.background : st.windowBg, rounding);
    Rect body = rect;
    const Id id = ctx.makeId(title);
    if (opt.header) {
        const float h = ctx.frameHeight();
        const Rect head{rect.min, {rect.max.x, rect.min.y + h}};
        list.rectFilled(head, st.header, rounding, CornerTop);
        list.textInRect(ctx.font(), head.expand(-pad(ctx), 0.0f), st.textDim, Context::displayText(title));
        body.min.y = head.max.y;
    }
    ctx.beginScrollRegion(id, body);
    ctx.pushId(id);
    ctx.pushScope(ScopeKind::Panel, Context::displayText(title));
    return true;
}

void endPanel(Context& ctx) {
    if (!ctx.popScope(ScopeKind::Panel)) return;
    ctx.popId();
    ctx.endScrollRegion();
}

} // namespace loom
