// Values: sliders, drag fields, progress bar, colour editor.

#include "loom/widgets/Values.hpp"

#include <type_traits>

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Values -----------------------------------------------------------------------------------------

namespace {
/// Shared slider body on a normalised value; returns true when `t` changed.
bool sliderBody(Context& ctx, std::string_view label, float& t, std::string_view valueText, float keyStep) {
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    const Rect frame = l.control;
    const Id id = ctx.makeId(label);
    const Interaction in = ctx.interact(id, frame);
    ctx.setLastItem(id, frame, in.hovered);
    const float grabW = ctx.px(st.grabWidth);
    const float span = std::max(1.0f, frame.width() - grabW);
    bool changed = false;
    if (in.held) {
        const float nt = std::clamp((ctx.input().mousePos.x - frame.min.x - grabW * 0.5f) / span, 0.0f, 1.0f);
        changed = nt != t;
        t = nt;
    }
    if (in.navStep != 0) { // Left / Right with the keyboard ring
        const float nt = std::clamp(t + keyStep * static_cast<float>(in.navStep), 0.0f, 1.0f);
        changed |= nt != t;
        t = nt;
    }
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(frame, in.hovered || in.held ? st.frameHover : st.frame, rounding);
    frameBorder(ctx, frame);
    const float gx = frame.min.x + span * t;
    const Rect fill{frame.min, {gx + grabW * 0.5f, frame.max.y}};
    list.rectFilled(fill, st.accent.fade(0.35f), rounding, CornerTopLeft | CornerBottomLeft);
    const Rect grab = Rect::xywh(gx, frame.min.y + ctx.px(2.0f), grabW, frame.height() - ctx.px(4.0f));
    list.rectFilled(grab, in.held ? st.accentHover : st.accent, ctx.px(st.rounding * 0.75f));
    list.textInRect(ctx.font(), frame, st.text, valueText, Align::Center);
    return changed;
}
} // namespace

bool sliderFloat(Context& ctx, std::string_view label, float& value, float min, float max, const SliderOptions& opt) {
    const int precision = opt.precision;
    const float range = max - min;
    float t = range != 0.0f ? std::clamp((value - min) / range, 0.0f, 1.0f) : 0.0f;
    const std::string_view txt = ctx.format("{:.{}f}", value, precision < 0 ? 2 : std::clamp(precision, 0, 9));
    if (!sliderBody(ctx, label, t, txt, 0.01f)) return false;
    const float old = value;
    value = min + t * range;
    if (precision >= 0) { // snap to the displayed precision
        const float q = std::pow(10.0f, static_cast<float>(precision));
        value = std::clamp(std::round(value * q) / q, std::min(min, max), std::max(min, max));
    }
    return edited(ctx, ctx.lastItemId(), value != old);
}

bool sliderInt(Context& ctx, std::string_view label, int& value, int min, int max) {
    const float range = static_cast<float>(max - min);
    float t = range != 0.0f ? std::clamp(static_cast<float>(value - min) / range, 0.0f, 1.0f) : 0.0f;
    if (!sliderBody(ctx, label, t, ctx.format("{}", value), range != 0.0f ? 1.0f / std::abs(range) : 0.0f)) return false;
    const int old = value;
    value = std::clamp(min + static_cast<int>(std::lround(t * range)), std::min(min, max), std::max(min, max));
    return edited(ctx, ctx.lastItemId(), value != old);
}

namespace {
struct DragState {
    double startValue = 0.0;
    float startX = 0.0f;
};

/// A drag field in `rect`; `marker` (alpha > 0) draws a coloured bar on its left (vector axes).
bool dragField(Context& ctx, Id id, Rect rect, double& value, float speed, double min, double max, std::string_view txt,
               Color marker = {0, 0, 0, 0}) {
    const Style& st = ctx.style();
    const Interaction in = ctx.interact(id, rect);
    ctx.setLastItem(id, rect, in.hovered);
    DragState& ds = ctx.state<DragState>(id);
    bool changed = false;
    if (in.pressed) {
        ds.startValue = value;
        ds.startX = ctx.input().mousePos.x;
    }
    if (in.held) {
        const float fine = ctx.input().mods.shift ? 0.1f : 1.0f;
        const double delta = static_cast<double>((ctx.input().mousePos.x - ds.startX) / ctx.scale() * speed * fine);
        const double nv = std::clamp(ds.startValue + delta, std::min(min, max), std::max(min, max));
        changed = nv != value;
        value = nv;
    }
    if (in.navStep != 0) { // Left / Right with the keyboard ring: 10 drag pixels (Shift: 1)
        const double step = static_cast<double>(speed) * (ctx.input().mods.shift ? 1.0 : 10.0);
        const double nv = std::clamp(value + step * in.navStep, std::min(min, max), std::max(min, max));
        changed |= nv != value;
        value = nv;
    }
    if (in.hovered || in.held) ctx.setCursor(Cursor::ResizeH);
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(rect, in.held ? st.buttonActive : (in.hovered ? st.frameHover : st.frame), rounding);
    frameBorder(ctx, rect);
    if (marker.a) list.rectFilled({rect.min, {rect.min.x + ctx.px(3.0f), rect.max.y}}, marker, rounding, CornerTopLeft | CornerBottomLeft);
    list.textInRect(ctx.font(), rect.expand(-ctx.px(4.0f), 0.0f), st.text, txt, Align::Center);
    return changed;
}

bool dragBody(Context& ctx, std::string_view label, double& value, float speed, double min, double max, std::string_view txt) {
    const Labeled l = labeled(ctx, label);
    return dragField(ctx, ctx.makeId(label), l.control, value, speed, min, max, txt);
}

/// Shared body of the vector fields: one drag field per component, side by side. The last item
/// afterwards is the component being dragged (or the whole widget), so the item-state queries
/// describe the edit in progress.
template <class T, class Format>
bool dragVector(Context& ctx, std::string_view label, std::span<T> values, float speed, double min, double max, Format format) {
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    const Id id = ctx.makeId(label);
    const std::size_t n = std::max<std::size_t>(values.size(), 1);
    const float gap = ctx.px(4.0f);
    const float w = (l.control.width() - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
    const Color markers[4] = {st.axisX, st.axisY, st.axisZ, st.textDim};
    bool changed = false;
    Id focusItem = 0;
    bool hovered = false;
    ctx.pushId(id);
    for (std::size_t i = 0; i < values.size(); ++i) {
        const float x = std::round(l.control.min.x + (w + gap) * static_cast<float>(i));
        const Rect r{{x, l.control.min.y}, {std::round(x + w), l.control.max.y}};
        const Id cid = ctx.makeId(static_cast<std::uint64_t>(i));
        double v = static_cast<double>(values[i]);
        bool c = dragField(ctx, cid, r, v, speed, min, max, format(values[i]), i < 4 ? markers[i] : st.textDim);
        if (c) {
            const T nv = static_cast<T>(std::is_integral_v<T> ? std::round(v) : v);
            c = nv != values[i];
            values[i] = nv;
        }
        if (c) ctx.markItemEdited(cid);
        changed |= c;
        hovered |= ctx.isItemHovered();
        if (ctx.isItemActive() || ctx.isItemDeactivated()) focusItem = cid;
    }
    ctx.popId();
    ctx.setLastItem(focusItem ? focusItem : id, l.control, hovered);
    return changed;
}
} // namespace

bool dragFloat(Context& ctx, std::string_view label, float& value, const DragOptions& opt) {
    double v = value;
    const std::string_view txt = ctx.format("{:.{}f}", value, std::clamp(opt.precision, 0, 9));
    if (!dragBody(ctx, label, v, opt.speed, opt.min, opt.max, txt)) return false;
    const auto nv = static_cast<float>(v);
    if (nv == value) return false;
    value = nv;
    return edited(ctx, ctx.lastItemId(), true);
}

bool dragInt(Context& ctx, std::string_view label, int& value, const DragIntOptions& opt) {
    double v = value;
    if (!dragBody(ctx, label, v, opt.speed, opt.min, opt.max, ctx.format("{}", value))) return false;
    const int nv = static_cast<int>(std::lround(v));
    if (nv == value) return false;
    value = nv;
    return edited(ctx, ctx.lastItemId(), true);
}

bool dragFloatN(Context& ctx, std::string_view label, std::span<float> values, const DragOptions& opt) {
    const int precision = std::clamp(opt.precision, 0, 9);
    return dragVector(ctx, label, values, opt.speed, opt.min, opt.max,
                      [&](float v) { return ctx.format("{:.{}f}", v, precision); });
}

bool dragIntN(Context& ctx, std::string_view label, std::span<int> values, const DragIntOptions& opt) {
    return dragVector(ctx, label, values, opt.speed, opt.min, opt.max, [&](int v) { return ctx.format("{}", v); });
}

void progressBar(Context& ctx, float fraction, std::string_view overlay) {
    const Style& st = ctx.style();
    const Rect r = ctx.allocate();
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(r, st.frame, rounding);
    frameBorder(ctx, r);
    if (fraction > 0.0f) list.rectFilled({r.min, {r.min.x + std::max(rounding * 2.0f, r.width() * fraction), r.max.y}}, st.accent, rounding);
    const std::string_view txt = overlay.empty() ? ctx.format("{:.0f}%", fraction * 100.0f) : overlay;
    list.textInRect(ctx.font(), r, st.text, txt, Align::Center);
}

bool colorEdit(Context& ctx, std::string_view label, std::span<float, 3> rgb, float* alpha) {
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    const Id id = ctx.makeId(label);
    const Interaction in = ctx.interact(id, l.control);
    ctx.setLastItem(id, l.control, in.hovered);
    const Id popup = id ^ 0xC010'0000'0000'0000ull;
    if (in.clicked && !ctx.wasPopupClosedByThisPress(popup)) ctx.openPopup(popup);

    auto to8 = [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    const Color c{to8(rgb[0]), to8(rgb[1]), to8(rgb[2]), alpha ? to8(*alpha) : std::uint8_t{255}};
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    const Rect swatch{l.control.min, {l.control.min.x + l.control.height() * 1.6f, l.control.max.y}};
    if (alpha) { // checkerboard shows transparency
        list.rectFilled(swatch, Color::hex(0xCCCCCC), rounding);
        const float q = swatch.height() * 0.5f;
        for (int i = 0; static_cast<float>(i) * q < swatch.width(); ++i)
            list.rectFilled(Rect::xywh(swatch.min.x + static_cast<float>(i) * q, swatch.min.y + (i % 2 ? 0.0f : q), q, q)
                                .intersect(swatch), Color::hex(0x888888));
    }
    list.rectFilled(swatch, c, rounding);
    list.rect(swatch, in.hovered ? st.accent : st.border, rounding, ctx.px(1.0f));
    const Rect hexRect{{swatch.max.x + pad(ctx), l.control.min.y}, l.control.max};
    list.textInRect(ctx.font(), hexRect, st.textDim,
                    alpha ? ctx.format("#{:02X}{:02X}{:02X}{:02X}", c.r, c.g, c.b, c.a) : ctx.format("#{:02X}{:02X}{:02X}", c.r, c.g, c.b));

    bool changed = false;
    if (ctx.beginPopup(popup, {.minWidth = std::max(l.control.width(), ctx.px(220.0f))})) {
        const SliderOptions three{.precision = 3};
        changed |= sliderFloat(ctx, "R", rgb[0], 0.0f, 1.0f, three);
        changed |= sliderFloat(ctx, "G", rgb[1], 0.0f, 1.0f, three);
        changed |= sliderFloat(ctx, "B", rgb[2], 0.0f, 1.0f, three);
        if (alpha) changed |= sliderFloat(ctx, "A", *alpha, 0.0f, 1.0f, three);
        ctx.endPopup();
    }
    ctx.setLastItem(id, l.control, in.hovered);
    return edited(ctx, id, changed);
}

} // namespace loom
