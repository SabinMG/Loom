// Menus: context menus, menu items, menu bar.

#include "loom/widgets/Menus.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Menus ---------------------------------------------------------------------------------------------

bool beginContextMenu(Context& ctx, std::string_view idLabel) {
    const Id id = ctx.makeId(idLabel);
    if (ctx.isItemHovered())
        for (const MouseButtonEvent& e : ctx.input().mouseEvents)
            if (e.button == MouseButton::Right && !e.down) {
                const Vec2 m = ctx.input().mousePos;
                ctx.openPopupAt(id, {m, m});
            }
    if (!ctx.beginPopup(id, {.minWidth = ctx.px(150.0f)})) return false;
    ctx.pushScope(ScopeKind::ContextMenu, idLabel);
    return true;
}

void endContextMenu(Context& ctx) {
    if (ctx.popScope(ScopeKind::ContextMenu)) ctx.endPopup();
}

bool menuItem(Context& ctx, std::string_view label, std::string_view shortcut, bool enabled) {
    const Style& st = ctx.style();
    const std::string_view shown = Context::displayText(label);
    const Rect r = ctx.allocate();
    const float labelW = ctx.font().measure(shown), keyW = shortcut.empty() ? 0.0f : ctx.font().measure(shortcut);
    ctx.reportContentWidth(labelW + keyW + pad(ctx) * (shortcut.empty() ? 2.0f : 5.0f));
    const Id id = ctx.makeId(label);
    const DisabledIf disabled(ctx, !enabled);
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    DrawList& list = ctx.drawList();
    if (in.hovered) list.rectFilled(r, st.accent.fade(0.8f), ctx.px(st.rounding * 0.75f));
    const Rect inner = r.expand(-pad(ctx), 0.0f);
    list.textInRect(ctx.font(), inner, st.text, shown);
    if (!shortcut.empty()) list.textInRect(ctx.font(), inner, st.textDim, shortcut, Align::Right);
    if (in.clicked) ctx.closeCurrentPopup();
    return in.clicked;
}

bool menuCheck(Context& ctx, std::string_view label, bool& value, std::string_view shortcut) {
    const Style& st = ctx.style();
    const std::string_view shown = Context::displayText(label);
    const Rect r = ctx.allocate();
    const float mark = ctx.frameHeight();
    const float labelW = ctx.font().measure(shown), keyW = shortcut.empty() ? 0.0f : ctx.font().measure(shortcut);
    ctx.reportContentWidth(mark + labelW + keyW + pad(ctx) * (shortcut.empty() ? 2.0f : 5.0f));
    const Id id = ctx.makeId(label);
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    DrawList& list = ctx.drawList();
    if (in.hovered) list.rectFilled(r, st.accent.fade(0.8f), ctx.px(st.rounding * 0.75f));
    if (value) {
        const float s = std::round(ctx.font().lineHeight() * 0.7f);
        const Vec2 o{r.min.x + (mark - s) * 0.5f, r.center().y - s * 0.5f};
        const Vec2 pts[3] = {{o.x + s * 0.12f, o.y + s * 0.52f}, {o.x + s * 0.40f, o.y + s * 0.80f}, {o.x + s * 0.90f, o.y + s * 0.20f}};
        list.polyline(pts, st.text, std::max(1.5f, ctx.px(2.0f)));
    }
    const Rect inner{{r.min.x + mark, r.min.y}, {r.max.x - pad(ctx), r.max.y}};
    list.textInRect(ctx.font(), inner, st.text, shown);
    if (!shortcut.empty()) list.textInRect(ctx.font(), inner, st.textDim, shortcut, Align::Right);
    if (in.clicked) {
        value = !value;
        ctx.closeCurrentPopup();
    }
    return edited(ctx, id, in.clicked);
}

void menuSeparator(Context& ctx) {
    const Rect r = ctx.allocate({0.0f, ctx.px(3.0f)});
    const float y = std::floor(r.center().y) + 0.5f;
    ctx.drawList().line({r.min.x, y}, {r.max.x, y}, ctx.style().separator, ctx.px(1.0f));
}

// ---- Menu bar ------------------------------------------------------------------------------------

bool beginMenuBar(Context& ctx, Rect rect) {
    const Id id = ctx.makeId("##menubar");
    MenuBarState& mb = ctx.state<MenuBarState>(id);
    mb.bar = rect;
    mb.x = rect.min.x + ctx.px(4.0f);
    WidgetScratch& sc = scratch(ctx);
    sc.menuBar = &mb;
    sc.menuBarId = id;
    ctx.pushId(id);
    ctx.drawList().rectFilled(rect, ctx.style().titleBg);
    ctx.pushScope(ScopeKind::MenuBar);
    return true;
}

void endMenuBar(Context& ctx) {
    if (!ctx.popScope(ScopeKind::MenuBar)) return;
    WidgetScratch& sc = scratch(ctx);
    sc.menuBar = nullptr;
    ctx.popId();
}

bool beginMenu(Context& ctx, std::string_view label) {
    WidgetScratch& sc = scratch(ctx);
    MenuBarState* mb = sc.menuBar;
    if (!mb) return false;
    const Style& st = ctx.style();
    const std::string_view shown = Context::displayText(label);
    const float w = ctx.font().measure(shown) + pad(ctx) * 2.0f;
    const Rect r{{mb->x, mb->bar.min.y + ctx.px(2.0f)}, {mb->x + w, mb->bar.max.y - ctx.px(2.0f)}};
    mb->x += w;
    const Id id = ctx.makeId(label);
    const Id popup = id ^ 0x3E40'0000'0000'0000ull;
    const Interaction in = ctx.interact(id, r, InteractPressOnDown);
    ctx.setLastItem(id, r, in.hovered);

    const bool barMenuOpen = mb->openPopup != 0 && ctx.isPopupOpen(mb->openPopup);
    bool open = ctx.isPopupOpen(popup);
    if (in.clicked && !open && !ctx.wasPopupClosedByThisPress(popup)) {
        ctx.openPopup(popup);
        open = true;
    } else if (barMenuOpen && !open && ctx.isMouseOver(r)) { // slide between menus
        ctx.openPopup(popup);
        open = true;
    }
    if (open) mb->openPopup = popup;

    DrawList& list = ctx.drawList();
    if (open) list.rectFilled(r, st.buttonActive, ctx.px(st.rounding));
    else if (in.hovered) list.rectFilled(r, st.buttonHover, ctx.px(st.rounding));
    list.textInRect(ctx.font(), r, st.text, shown, Align::Center);

    if (!ctx.beginPopup(popup, {.minWidth = ctx.px(180.0f)})) return false;
    ctx.pushScope(ScopeKind::Menu, shown);
    return true;
}

void endMenu(Context& ctx) {
    if (ctx.popScope(ScopeKind::Menu)) ctx.endPopup();
}

} // namespace loom
