#pragma once
// Helpers shared by the standard widgets (src/widgets/*.cpp). Not part of the public API.
// Everything here is built on the public Context API, like the widgets themselves.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "loom/Context.hpp"
#include "loom/DrawList.hpp"
#include "loom/Widgets.hpp" // widgets may build on each other (combo uses selectable, ...)

#include "loom/detail/Utf8.hpp"

namespace loom::detail {

constexpr Id kScratchId = 0x5745'4447'4554'5331ull; // per-context widget scratch state

struct TabBarState {
    Id selected = 0;
    Rect bar;
    float x = 0.0f;
    bool selectedSeen = false;
};

struct MenuBarState {
    Id openPopup = 0; ///< popup of the menu that was opened from this bar
    Rect bar;
    float x = 0.0f;
};

/// Retained table data (column widths, sort order) plus the state of the table being built.
struct TableState {
    std::vector<float> weights; ///< share of the table width per column (sums to 1)
    int sortColumn = -1;
    bool sortAscending = true;
    bool sortChanged = false;
    // This frame.
    TableState* parent = nullptr; ///< enclosing table (tables nest)
    std::uint32_t flags = 0;
    std::vector<float> colX;      ///< column edges, n + 1
    Vec2 cellPad;
    float top = 0.0f, bodyTop = 0.0f, outerBottom = 0.0f, outerRight = 0.0f;
    float rowTop = 0.0f, rowBottom = 0.0f;
    int row = -1, col = -1;
    std::uint32_t rowBg = 0;      ///< deferred background quad of the open row
    bool rowOpen = false, inCell = false, scrolling = false;
};

/// ListClipper inside a table: closes the open row so it can be measured, and sets the row
/// counter after skipped rows (stripes and ids follow the data index).
void tableClipperFlush(Context& ctx);
void tableClipperSkip(Context& ctx, int lastRow);

struct WidgetScratch {
    TableState* table = nullptr;
    TabBarState* tabBar = nullptr;
    MenuBarState* menuBar = nullptr;
    Id menuBarId = 0;
    Id lastInput = 0;
    Id submittedId = 0;
    std::uint64_t submittedFrame = 0;
};

inline WidgetScratch& scratch(Context& ctx) { return ctx.state<WidgetScratch>(kScratchId); }

struct OpenState {
    bool open = false;
    bool initialised = false;
};

struct Labeled {
    Rect full;
    Rect control;
};

/// Allocates a row and splits it into label column + control. `labelTop` keeps the label on
/// the first line for tall controls.
inline Labeled labeled(Context& ctx, std::string_view label, float height = 0.0f, bool labelTop = false) {
    const Rect full = ctx.allocate({0.0f, height});
    const std::string_view shown = Context::displayText(label);
    if (shown.empty()) return {full, full};
    const Style& st = ctx.style();
    const float labelW = std::floor(full.width() * st.labelRatio);
    const float gap = ctx.px(st.itemSpacing.x);
    Rect labelRect{full.min, {full.min.x + labelW - gap, full.max.y}};
    if (labelTop) labelRect.max.y = labelRect.min.y + ctx.frameHeight();
    ctx.drawList().textInRect(ctx.font(), labelRect, st.text, shown);
    ctx.reportContentWidth(std::ceil((ctx.font().measure(shown) + gap) / std::max(0.05f, st.labelRatio)));
    return {full, {{full.min.x + labelW, full.min.y}, full.max}};
}

/// Records a value change for Context::isItemEdited() and returns `changed`.
inline bool edited(Context& ctx, Id id, bool changed) {
    if (changed) ctx.markItemEdited(id);
    return changed;
}

/// Wraps a widget body in a disabled scope when `enabled` is false (ButtonOptions::enabled etc.).
struct DisabledIf {
    Context& ctx;
    explicit DisabledIf(Context& c, bool disabled) : ctx(c) { ctx.beginDisabled(disabled); }
    ~DisabledIf() { ctx.endDisabled(); }
    DisabledIf(const DisabledIf&) = delete;
    DisabledIf& operator=(const DisabledIf&) = delete;
};

/// Outlines a framed control when Style::frameBorderWidth is set.
inline void frameBorder(Context& ctx, Rect r) {
    const Style& st = ctx.style();
    if (st.frameBorderWidth > 0.0f) ctx.drawList().rect(r, st.border, ctx.px(st.rounding), std::max(1.0f, ctx.px(st.frameBorderWidth)));
}

inline float pad(Context& ctx) { return ctx.px(ctx.style().framePadding.x); }

inline void arrow(DrawList& list, Vec2 c, float a, bool down, Color col) {
    if (down) list.triangleFilled({c.x - a, c.y - a * 0.5f}, {c.x + a, c.y - a * 0.5f}, {c.x, c.y + a * 0.6f}, col);
    else list.triangleFilled({c.x - a * 0.5f, c.y - a}, {c.x + a * 0.6f, c.y}, {c.x - a * 0.5f, c.y + a}, col);
}

} // namespace loom::detail
