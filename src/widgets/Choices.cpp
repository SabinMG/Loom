// Choices: combo box, list box.

#include "loom/widgets/Choices.hpp"

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

// ---- Choices -----------------------------------------------------------------------------------------

bool combo(Context& ctx, std::string_view label, int& current, std::span<const std::string_view> items) {
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    const Id id = ctx.makeId(label);
    const Id popup = id ^ 0xC0B0'0000'0000'0000ull;
    const Interaction in = ctx.interact(id, l.control);
    ctx.setLastItem(id, l.control, in.hovered);
    const bool open = ctx.isPopupOpen(popup);
    if (in.clicked && !open && !ctx.wasPopupClosedByThisPress(popup)) ctx.openPopup(popup);

    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(l.control, open ? st.buttonActive : (in.hovered ? st.buttonHover : st.button), rounding);
    frameBorder(ctx, l.control);
    const float arrowW = ctx.frameHeight();
    const bool valid = current >= 0 && current < static_cast<int>(items.size());
    list.textInRect(ctx.font(), {{l.control.min.x + pad(ctx), l.control.min.y}, {l.control.max.x - arrowW, l.control.max.y}}, st.text,
                    valid ? items[static_cast<std::size_t>(current)] : std::string_view{});
    arrow(list, {l.control.max.x - arrowW * 0.5f, l.control.center().y}, std::round(ctx.font().lineHeight() * 0.2f), true, st.textDim);

    bool changed = false;
    if (ctx.beginPopup(popup, {.minWidth = l.control.width()})) {
        for (std::size_t i = 0; i < items.size(); ++i) {
            ctx.pushId(static_cast<std::uint64_t>(i));
            if (selectable(ctx, items[i], static_cast<int>(i) == current)) {
                changed = current != static_cast<int>(i);
                current = static_cast<int>(i);
                ctx.closeCurrentPopup();
            }
            ctx.popId();
        }
        ctx.endPopup();
    }
    ctx.setLastItem(id, l.control, in.hovered); // the combo, not the popup's last row
    return edited(ctx, id, changed);
}

bool listBox(Context& ctx, std::string_view label, int& current, std::span<const std::string_view> items, int visibleRows) {
    const Style& st = ctx.style();
    const float rowH = ctx.frameHeight() + ctx.px(st.itemSpacing.y);
    const float height = rowH * static_cast<float>(std::max(1, visibleRows)) + ctx.px(8.0f) - ctx.px(st.itemSpacing.y);
    const Labeled l = labeled(ctx, label, height, true);
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(l.control, st.frame, rounding);
    list.rect(l.control, st.border, rounding, ctx.px(1.0f));
    const Id id = ctx.makeId(label);
    bool changed = false;
    ctx.beginScrollRegion(id, l.control);
    ctx.pushId(id);
    for (std::size_t i = 0; i < items.size(); ++i) {
        ctx.pushId(static_cast<std::uint64_t>(i));
        if (selectable(ctx, items[i], static_cast<int>(i) == current) && current != static_cast<int>(i)) {
            current = static_cast<int>(i);
            changed = true;
        }
        ctx.popId();
    }
    ctx.popId();
    ctx.endScrollRegion();
    ctx.setLastItem(id, l.control, ctx.isMouseOver(l.control));
    return edited(ctx, id, changed);
}

} // namespace loom
