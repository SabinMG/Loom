#include "loom/widgets/Tables.hpp"

#include "WidgetsInternal.hpp"

namespace loom {
using namespace detail;

namespace {
constexpr Id kResizeSalt = 0x7AB1'E000'0000'0000ull;
constexpr Id kHeaderSalt = 0x7AB1'E100'0000'0000ull;
constexpr Id kBodySalt = 0x7AB1'E200'0000'0000ull;

void endCell(Context& ctx, TableState& t) {
    if (!t.inCell) return;
    const float gap = ctx.px(ctx.style().itemSpacing.y);
    t.rowBottom = std::max(t.rowBottom, ctx.cursor().y - gap + t.cellPad.y);
    ctx.popId();
    ctx.popColumn();
    t.inCell = false;
}

/// Closes the open row: its height is known now, so its background and border can be placed.
void endRow(Context& ctx, TableState& t) {
    endCell(ctx, t);
    if (!t.rowOpen) return;
    const Style& st = ctx.style();
    const Rect r{{t.colX.front(), t.rowTop}, {t.colX.back(), t.rowBottom}};
    Color bg{0, 0, 0, 0};
    if ((t.flags & TableRowStripes) && t.row % 2 == 1) bg = st.tableStripe;
    if ((t.flags & TableRowHover) && ctx.isMouseOver(r)) bg = st.headerHover.fade(0.5f);
    DrawList& list = ctx.drawList();
    list.setDeferredRect(t.rowBg, r, bg);
    if (t.flags & TableBorders) list.line({r.min.x, r.max.y - 0.5f}, {r.max.x, r.max.y - 0.5f}, st.border.fade(0.6f), ctx.px(1.0f));
    ctx.setCursorY(t.rowBottom);
    t.rowOpen = false;
}

void layoutColumns(TableState& t, float x0, float x1) {
    const std::size_t n = t.weights.size();
    t.colX.resize(n + 1);
    float acc = 0.0f;
    t.colX[0] = x0;
    for (std::size_t i = 0; i < n; ++i) {
        acc += t.weights[i];
        t.colX[i + 1] = std::round(x0 + (x1 - x0) * acc);
    }
    t.colX[n] = x1;
}

void initWeights(Context& ctx, TableState& t, std::span<const TableColumn> columns, float total) {
    float fixed = 0.0f;
    int shares = 0;
    for (const TableColumn& c : columns) {
        if (c.width > 0.0f) fixed += ctx.px(c.width);
        else ++shares;
    }
    const float free = std::max(0.0f, total - fixed);
    t.weights.assign(columns.size(), 0.0f);
    float sum = 0.0f;
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const float w = columns[i].width > 0.0f ? ctx.px(columns[i].width) : (shares > 0 ? free / static_cast<float>(shares) : 0.0f);
        t.weights[i] = std::max(w, 1.0f);
        sum += t.weights[i];
    }
    for (float& w : t.weights) w /= sum;
}

void header(Context& ctx, TableState& t, std::span<const TableColumn> columns, Rect hr) {
    const Style& st = ctx.style();
    DrawList& list = ctx.drawList();
    const std::size_t n = columns.size();
    list.rectFilled(hr, st.header);

    // Resize grips first, so they win the press over the header cells.
    if (t.flags & TableResizable)
        for (std::size_t i = 0; i + 1 < n; ++i) {
            const float bx = t.colX[i + 1];
            const Rect grip{{bx - ctx.px(3.0f), hr.min.y}, {bx + ctx.px(3.0f), hr.max.y}};
            const Interaction g = ctx.interact(ctx.makeId(kResizeSalt + i), grip, InteractNoNav);
            if (g.hovered || g.held) ctx.setCursor(Cursor::ResizeH);
            if (g.held) {
                const float minW = ctx.px(24.0f);
                const float left = t.colX[i], right = t.colX[i + 2];
                const float total = std::max(1.0f, t.colX.back() - t.colX.front());
                const float nx = std::clamp(ctx.input().mousePos.x, left + minW, std::max(left + minW, right - minW));
                const float pair = t.weights[i] + t.weights[i + 1];
                t.weights[i] = std::min(pair, (nx - left) / total);
                t.weights[i + 1] = pair - t.weights[i];
                layoutColumns(t, t.colX.front(), t.colX.back());
            }
            if (g.hovered || g.held) list.line({t.colX[i + 1], hr.min.y}, {t.colX[i + 1], hr.max.y}, st.accent, ctx.px(2.0f));
        }

    for (std::size_t i = 0; i < n; ++i) {
        const Rect cell{{t.colX[i], hr.min.y}, {t.colX[i + 1], hr.max.y}};
        const bool sorted = t.sortColumn == static_cast<int>(i);
        if (t.flags & TableSortable) {
            const Id id = ctx.makeId(kHeaderSalt + i);
            const Interaction in = ctx.interact(id, cell);
            ctx.setLastItem(id, cell, in.hovered);
            if (in.clicked) {
                if (sorted) t.sortAscending = !t.sortAscending;
                else {
                    t.sortColumn = static_cast<int>(i);
                    t.sortAscending = true;
                }
                t.sortChanged = true;
            }
            if (in.hovered) list.rectFilled(cell, st.headerHover);
        }
        Rect textRect = cell.expand(-t.cellPad.x, 0.0f);
        if (t.sortColumn == static_cast<int>(i)) {
            const float a = std::round(ctx.font().lineHeight() * 0.2f);
            const Vec2 c{textRect.max.x - a, cell.center().y};
            if (t.sortAscending) list.triangleFilled({c.x - a, c.y + a * 0.6f}, {c.x + a, c.y + a * 0.6f}, {c.x, c.y - a * 0.6f}, st.text);
            else list.triangleFilled({c.x - a, c.y - a * 0.6f}, {c.x + a, c.y - a * 0.6f}, {c.x, c.y + a * 0.6f}, st.text);
            textRect.max.x -= a * 3.0f;
        }
        list.textInRect(ctx.font(), textRect, st.text, Context::displayText(columns[i].label));
        if ((t.flags & TableBorders) && i + 1 < n) list.line({cell.max.x, cell.min.y}, {cell.max.x, cell.max.y}, st.border, ctx.px(1.0f));
    }
    if (t.flags & TableBorders) list.line({hr.min.x, hr.max.y - 0.5f}, {hr.max.x, hr.max.y - 0.5f}, st.border, ctx.px(1.0f));
}
} // namespace

void detail::tableClipperFlush(Context& ctx) {
    if (TableState* t = scratch(ctx).table) endRow(ctx, *t);
}

void detail::tableClipperSkip(Context& ctx, int lastRow) {
    if (TableState* t = scratch(ctx).table) t->row = lastRow;
}

bool beginTable(Context& ctx, std::string_view idLabel, std::span<const TableColumn> columns, const TableOptions& opt) {
    if (columns.empty()) return false;
    const Style& st = ctx.style();
    const Id id = ctx.makeId(idLabel);
    TableState& t = ctx.state<TableState>(id);
    t.flags = opt.flags;
    t.cellPad = {ctx.px(6.0f), ctx.px(3.0f)};
    t.scrolling = opt.height > 0.0f;
    t.sortChanged = false;
    const float headerH = (opt.flags & TableNoHeader) ? 0.0f : ctx.frameHeight() + t.cellPad.y * 2.0f;

    float x0 = 0.0f, x1 = 0.0f, top = 0.0f;
    if (t.scrolling) {
        const Rect outer = ctx.allocate({0.0f, headerH + ctx.px(opt.height)});
        x0 = outer.min.x;
        x1 = outer.max.x - ctx.px(st.scrollbarWidth) - ctx.px(6.0f); // keep the scrollbar gutter free
        top = outer.min.y;
        t.outerBottom = outer.max.y;
    } else {
        const Rect avail = ctx.availableRegion();
        x0 = avail.min.x;
        x1 = avail.max.x;
        top = ctx.cursor().y;
    }
    if (t.weights.size() != columns.size()) initWeights(ctx, t, columns, x1 - x0);
    layoutColumns(t, x0, x1);

    WidgetScratch& sc = scratch(ctx);
    t.parent = sc.table;
    sc.table = &t;
    ctx.pushId(id);
    t.outerRight = t.scrolling ? x1 + ctx.px(st.scrollbarWidth) + ctx.px(6.0f) : x1;
    if (headerH > 0.0f) header(ctx, t, columns, {{x0, top}, {t.outerRight, top + headerH}});
    t.top = top;
    t.bodyTop = top + headerH;
    if (t.scrolling) ctx.beginScrollRegion(id ^ kBodySalt, {{x0, t.bodyTop}, {t.outerRight, t.outerBottom}});
    else ctx.setCursorY(t.bodyTop);
    t.row = -1;
    t.col = -1;
    t.rowOpen = false;
    t.inCell = false;
    ctx.reportContentWidth(static_cast<float>(columns.size()) * ctx.px(24.0f));
    ctx.pushScope(ScopeKind::Table, idLabel);
    return true;
}

void tableNextRow(Context& ctx) {
    TableState* t = scratch(ctx).table;
    if (!t) return ctx.reportError("tableNextRow() outside beginTable()/endTable()");
    endRow(ctx, *t);
    ++t->row;
    t->col = -1;
    t->rowOpen = true;
    t->rowTop = ctx.cursor().y;
    t->rowBottom = t->rowTop + ctx.frameHeight() + t->cellPad.y * 2.0f;
    t->rowBg = ctx.drawList().deferredRect();
}

bool tableNextColumn(Context& ctx) {
    TableState* t = scratch(ctx).table;
    if (!t) {
        ctx.reportError("tableNextColumn() outside beginTable()/endTable()");
        return false;
    }
    if (!t->rowOpen || t->col + 1 >= static_cast<int>(t->weights.size())) tableNextRow(ctx);
    else endCell(ctx, *t);
    ++t->col;
    const auto c = static_cast<std::size_t>(t->col);
    ctx.pushColumn(t->colX[c] + t->cellPad.x, t->colX[c + 1] - t->cellPad.x);
    ctx.setCursorY(t->rowTop + t->cellPad.y);
    ctx.pushId(static_cast<std::uint64_t>(c));
    t->inCell = true;
    return true;
}

void endTable(Context& ctx) {
    WidgetScratch& sc = scratch(ctx);
    TableState* t = sc.table;
    if (t) endRow(ctx, *t); // closes the open cell (its column and id) first
    if (!ctx.popScope(ScopeKind::Table) || !t) return;
    const Style& st = ctx.style();
    const float bottom = ctx.cursor().y;
    if (t->flags & TableBorders) {
        const float lineBottom = t->scrolling ? ctx.visibleRegion().max.y : bottom;
        for (std::size_t i = 1; i + 1 < t->colX.size(); ++i)
            ctx.drawList().line({t->colX[i], t->bodyTop}, {t->colX[i], lineBottom}, st.border.fade(0.6f), ctx.px(1.0f));
    }
    if (t->scrolling) ctx.endScrollRegion();
    else ctx.setCursorY(bottom + ctx.px(st.itemSpacing.y));
    if (t->flags & TableBorders) {
        const float outerBottom = t->scrolling ? t->outerBottom : bottom;
        ctx.drawList().rect({{t->colX.front(), t->top}, {t->outerRight, outerBottom}}, st.border, 0.0f, ctx.px(1.0f));
    }
    ctx.popId();
    sc.table = t->parent;
}

TableSort tableSort(Context& ctx) {
    const TableState* t = scratch(ctx).table;
    if (!t) return {};
    return {t->sortColumn, t->sortAscending, t->sortChanged};
}

} // namespace loom
