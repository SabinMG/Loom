// Buttons and toggles: button, checkbox, radio, switch, segmented, selectable.

#include "loom/widgets/Buttons.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Buttons & toggles ---------------------------------------------------------------------------

bool button(Context& ctx, std::string_view label, const ButtonOptions& opt) {
    const Style& st = ctx.style();
    const std::string_view shown = Context::displayText(label);
    const float textW = ctx.font().measure(shown);
    const Rect r = ctx.allocate(opt.size);
    ctx.reportContentWidth(opt.size.x > 0.0f ? opt.size.x : textW + pad(ctx) * 2.0f);
    const Id id = ctx.makeId(label);
    const DisabledIf disabled(ctx, !opt.enabled);
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);

    Color bg = opt.primary ? st.accent : st.button;
    if (in.held) bg = st.buttonActive;
    else if (in.hovered) bg = opt.primary ? st.accentHover : st.buttonHover;
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(r, bg, rounding);
    frameBorder(ctx, r);
    list.textInRect(ctx.font(), r.expand(-pad(ctx), 0.0f), st.text, shown, Align::Center);
    if (in.hovered) ctx.setCursor(Cursor::Hand);
    return in.clicked;
}

namespace {
/// Shared layout of checkbox / radio: a square marker then the label; the whole thing is clickable.
Interaction markerRow(Context& ctx, std::string_view label, Rect& marker) {
    const Rect full = ctx.allocate();
    const std::string_view shown = Context::displayText(label);
    const float size = std::round(ctx.font().lineHeight() * 0.95f);
    marker = Rect::xywh(full.min.x, std::round(full.center().y - size * 0.5f), size, size);
    const float textX = marker.max.x + pad(ctx) * 0.75f;
    const float textW = ctx.font().measure(shown);
    const Rect hit{full.min, {std::min(full.max.x, textX + textW), full.max.y}};
    const Id id = ctx.makeId(label);
    const Interaction in = ctx.interact(id, hit);
    ctx.setLastItem(id, hit, in.hovered);
    ctx.reportContentWidth(textX - full.min.x + textW);
    ctx.drawList().textInRect(ctx.font(), {{textX, full.min.y}, full.max}, ctx.style().text, shown);
    return in;
}
} // namespace

bool checkbox(Context& ctx, std::string_view label, bool& value) {
    Rect box;
    const Interaction in = markerRow(ctx, label, box);
    if (in.clicked) value = !value;
    const Style& st = ctx.style();
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(3.0f);
    if (value) {
        list.rectFilled(box, in.hovered ? st.accentHover : st.accent, rounding);
        const float s = box.width();
        const Vec2 o = box.min;
        const Vec2 pts[3] = {{o.x + s * 0.22f, o.y + s * 0.52f}, {o.x + s * 0.42f, o.y + s * 0.72f}, {o.x + s * 0.78f, o.y + s * 0.30f}};
        list.polyline(pts, st.onAccent, std::max(1.5f, ctx.px(2.0f)));
    } else {
        list.rectFilled(box, in.hovered ? st.frameHover : st.frame, rounding);
        list.rect(box, in.hovered ? st.accent : st.border, rounding, ctx.px(1.0f));
    }
    return edited(ctx, ctx.lastItemId(), in.clicked);
}

bool radioButton(Context& ctx, std::string_view label, int& value, int option) {
    Rect box;
    const Interaction in = markerRow(ctx, label, box);
    const bool changed = in.clicked && value != option;
    if (in.clicked) value = option;
    const Style& st = ctx.style();
    DrawList& list = ctx.drawList();
    const Vec2 c = box.center();
    const float radius = box.width() * 0.5f;
    if (value == option) {
        list.circleFilled(c, radius, in.hovered ? st.accentHover : st.accent);
        list.circleFilled(c, radius * 0.4f, st.onAccent);
    } else {
        list.circleFilled(c, radius, in.hovered ? st.frameHover : st.frame);
        list.circle(c, radius - 0.5f, in.hovered ? st.accent : st.border, ctx.px(1.0f));
    }
    return edited(ctx, ctx.lastItemId(), changed);
}

bool toggleSwitch(Context& ctx, std::string_view label, bool& value) {
    struct Anim {
        float t = -1.0f;
        double last = 0.0;
    };
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    const float h = std::round(ctx.font().lineHeight() * 0.95f);
    const Rect track = Rect::xywh(l.control.min.x, std::round(l.control.center().y - h * 0.5f), std::round(h * 1.8f), h);
    const Id id = ctx.makeId(label);
    const Interaction in = ctx.interact(id, track);
    ctx.setLastItem(id, track, in.hovered);
    if (in.clicked) value = !value;

    Anim& anim = ctx.state<Anim>(id);
    const float target = value ? 1.0f : 0.0f;
    if (anim.t < 0.0f) anim.t = target;
    const auto dt = static_cast<float>(std::clamp(ctx.time() - anim.last, 0.0, 0.1));
    anim.last = ctx.time();
    anim.t = target > anim.t ? std::min(target, anim.t + dt * 8.0f) : std::max(target, anim.t - dt * 8.0f);

    DrawList& list = ctx.drawList();
    const Color bg = Color::lerp(in.hovered ? st.buttonHover : st.button, in.hovered ? st.accentHover : st.accent, anim.t);
    list.rectFilled(track, bg, h * 0.5f);
    const float r = h * 0.5f - ctx.px(2.0f);
    const float cx = track.min.x + h * 0.5f + (track.width() - h) * anim.t;
    list.circleFilled({cx, track.center().y}, r, st.onAccent);
    return edited(ctx, id, in.clicked);
}

bool segmented(Context& ctx, std::string_view label, std::span<const std::string_view> items, int& value) {
    if (items.empty()) return false;
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    const auto n = static_cast<float>(items.size());
    bool changed = false;
    ctx.pushId(label);
    float widest = 0.0f;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float x0 = std::round(l.control.min.x + l.control.width() * static_cast<float>(i) / n);
        const float x1 = std::round(l.control.min.x + l.control.width() * static_cast<float>(i + 1) / n);
        const Rect cell{{x0, l.control.min.y}, {x1, l.control.max.y}};
        const Id id = ctx.makeId(static_cast<std::uint64_t>(i));
        const Interaction in = ctx.interact(id, cell);
        if (in.clicked && value != static_cast<int>(i)) {
            value = static_cast<int>(i);
            changed = true;
        }
        const bool sel = value == static_cast<int>(i);
        std::uint8_t corners = CornerNone;
        if (i == 0) corners |= CornerTopLeft | CornerBottomLeft;
        if (i + 1 == items.size()) corners |= CornerTopRight | CornerBottomRight;
        const Color bg = sel ? (in.hovered ? st.accentHover : st.accent) : (in.hovered ? st.buttonHover : st.button);
        list.rectFilled(cell, bg, rounding, corners);
        if (i > 0 && !sel && value != static_cast<int>(i) - 1)
            list.line({x0, cell.min.y + ctx.px(4.0f)}, {x0, cell.max.y - ctx.px(4.0f)}, st.windowBg, ctx.px(1.0f));
        list.textInRect(ctx.font(), cell.expand(-ctx.px(4.0f), 0.0f), st.text, items[i], Align::Center);
        widest = std::max(widest, ctx.font().measure(items[i]));
    }
    ctx.popId();
    ctx.setLastItem(ctx.makeId(label), l.control, ctx.isMouseOver(l.control));
    ctx.reportContentWidth((widest + pad(ctx) * 2.0f) * n / (Context::displayText(label).empty() ? 1.0f : 1.0f - st.labelRatio));
    frameBorder(ctx, l.control);
    return edited(ctx, ctx.lastItemId(), changed);
}

bool selectable(Context& ctx, std::string_view label, bool selected) {
    const Style& st = ctx.style();
    const std::string_view shown = Context::displayText(label);
    const Rect r = ctx.allocate();
    ctx.reportContentWidth(ctx.font().measure(shown) + pad(ctx) * 2.0f);
    const Id id = ctx.makeId(label);
    const Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding * 0.75f);
    if (selected) list.rectFilled(r, st.selection, rounding);
    else if (in.hovered) list.rectFilled(r, st.headerHover, rounding);
    list.textInRect(ctx.font(), r.expand(-pad(ctx), 0.0f), st.text, shown);
    return in.clicked;
}

} // namespace loom
