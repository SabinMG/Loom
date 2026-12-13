// Structure: collapsing headers, tree nodes, tab bars, child regions.

#include "loom/widgets/Structure.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Structure -----------------------------------------------------------------------------------------

bool collapsingHeader(Context& ctx, std::string_view label, bool defaultOpen) {
    const Style& st = ctx.style();
    const Id id = ctx.makeId(label);
    OpenState& os = ctx.state<OpenState>(id);
    if (!os.initialised) {
        os.open = defaultOpen;
        os.initialised = true;
    }
    const Rect r = ctx.allocate();
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    if (in.clicked) os.open = !os.open;
    DrawList& list = ctx.drawList();
    list.rectFilled(r, in.hovered ? st.headerHover : st.header, ctx.px(st.rounding));
    const float a = std::round(ctx.font().lineHeight() * 0.2f);
    arrow(list, {r.min.x + pad(ctx) + a, r.center().y}, a, os.open, st.textDim);
    list.textInRect(ctx.font(), {{r.min.x + pad(ctx) * 1.5f + a * 2.0f, r.min.y}, r.max}, st.text, Context::displayText(label));
    ctx.reportContentWidth(ctx.font().measure(Context::displayText(label)) + pad(ctx) * 3.0f + a * 2.0f);
    return os.open;
}

bool beginTreeNode(Context& ctx, std::string_view label, bool defaultOpen) {
    const Style& st = ctx.style();
    const Id id = ctx.makeId(label);
    OpenState& os = ctx.state<OpenState>(id);
    if (!os.initialised) {
        os.open = defaultOpen;
        os.initialised = true;
    }
    const Rect r = ctx.allocate();
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    if (in.clicked) os.open = !os.open;
    DrawList& list = ctx.drawList();
    if (in.hovered) list.rectFilled(r, st.headerHover.fade(0.6f), ctx.px(st.rounding));
    const float a = std::round(ctx.font().lineHeight() * 0.2f);
    arrow(list, {r.min.x + a + ctx.px(2.0f), r.center().y}, a, os.open, st.textDim);
    list.textInRect(ctx.font(), {{r.min.x + a * 2.0f + ctx.px(8.0f), r.min.y}, r.max}, st.text, Context::displayText(label));
    ctx.reportContentWidth(ctx.font().measure(Context::displayText(label)) + a * 2.0f + ctx.px(8.0f));
    if (os.open) {
        ctx.indent();
        ctx.pushId(label);
        ctx.pushScope(ScopeKind::TreeNode, Context::displayText(label));
    }
    return os.open;
}

void endTreeNode(Context& ctx) {
    if (!ctx.popScope(ScopeKind::TreeNode)) return;
    ctx.popId();
    ctx.unindent();
}

bool beginTabBar(Context& ctx, std::string_view idLabel) {
    const Id id = ctx.makeId(idLabel);
    TabBarState& tb = ctx.state<TabBarState>(id);
    tb.bar = ctx.allocate();
    tb.x = tb.bar.min.x;
    tb.selectedSeen = false;
    scratch(ctx).tabBar = &tb;
    ctx.pushId(id);
    const float y = tb.bar.max.y - 0.5f;
    ctx.drawList().line({tb.bar.min.x, y}, {tb.bar.max.x, y}, ctx.style().border, ctx.px(1.0f));
    ctx.pushScope(ScopeKind::TabBar, idLabel);
    return true;
}

bool tabItem(Context& ctx, std::string_view label) {
    TabBarState* tb = scratch(ctx).tabBar;
    if (!tb) return false;
    const Style& st = ctx.style();
    const std::string_view shown = Context::displayText(label);
    const float w = ctx.font().measure(shown) + pad(ctx) * 2.0f;
    const Rect r = Rect::xywh(tb->x, tb->bar.min.y, w, tb->bar.height());
    tb->x += w + ctx.px(2.0f);
    const Id id = ctx.makeId(label);
    if (tb->selected == 0) tb->selected = id;
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    if (in.clicked) tb->selected = id;
    const bool sel = tb->selected == id;
    if (sel) tb->selectedSeen = true;
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    if (sel) list.rectFilled(r, st.header, rounding, CornerTop);
    else if (in.hovered) list.rectFilled(r, st.headerHover.fade(0.7f), rounding, CornerTop);
    if (sel) list.rectFilled({{r.min.x, r.max.y - ctx.px(2.0f)}, r.max}, st.accent);
    list.textInRect(ctx.font(), r, sel ? st.text : st.textDim, shown, Align::Center);
    ctx.reportContentWidth(tb->x - tb->bar.min.x);
    return sel;
}

void endTabBar(Context& ctx) {
    if (!ctx.popScope(ScopeKind::TabBar)) return;
    WidgetScratch& sc = scratch(ctx);
    if (sc.tabBar && !sc.tabBar->selectedSeen) sc.tabBar->selected = 0; // selected tab vanished
    sc.tabBar = nullptr;
    ctx.popId();
}

bool beginChild(Context& ctx, std::string_view idLabel, float heightLogical) {
    const Rect avail = ctx.availableRegion();
    const float h = heightLogical > 0.0f ? ctx.px(heightLogical) : std::max(ctx.px(40.0f), avail.height());
    const Rect r = ctx.allocate({0.0f, h});
    const Style& st = ctx.style();
    DrawList& list = ctx.drawList();
    list.rectFilled(r, st.frame.fade(0.5f), ctx.px(st.rounding));
    list.rect(r, st.border, ctx.px(st.rounding), ctx.px(1.0f));
    const Id id = ctx.makeId(idLabel);
    ctx.beginScrollRegion(id, r);
    ctx.pushId(id);
    ctx.pushScope(ScopeKind::Child, idLabel);
    return true;
}

void endChild(Context& ctx) {
    if (!ctx.popScope(ScopeKind::Child)) return;
    ctx.popId();
    ctx.endScrollRegion();
}

} // namespace loom
