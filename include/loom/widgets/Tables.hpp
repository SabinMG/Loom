#pragma once
// Tables: columns with a header, resizing, sorting, striped and hover-highlighted rows.

#include <cstdint>
#include <span>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

enum TableFlags : std::uint32_t {
    TableFlagsNone = 0,
    TableBorders = 1u << 0,    ///< lines between rows and columns, and around the table
    TableRowStripes = 1u << 1, ///< every other row gets Style::tableStripe
    TableRowHover = 1u << 2,   ///< highlight the row under the mouse
    TableResizable = 1u << 3,  ///< drag the header's column borders
    TableSortable = 1u << 4,   ///< click a header to sort by it (see tableSort())
    TableNoHeader = 1u << 5,
};

struct TableColumn {
    std::string_view label;
    float width = 0.0f; ///< initial width in logical pixels; 0 = share the free width
};

struct TableOptions {
    std::uint32_t flags = TableBorders | TableRowStripes | TableRowHover | TableResizable;
    float height = 0.0f; ///< logical pixels; > 0 = the body scrolls under a fixed header
};

struct TableSort {
    int column = -1;        ///< -1 = unsorted
    bool ascending = true;
    bool changed = false;   ///< the user changed it this frame: sort your data again
};

/// A table. Rows can hold any widgets, several per cell:
///
///     if (loom::beginTable(ctx, "files", columns, {.flags = loom::TableSortable | loom::TableBorders})) {
///         for (const File& f : files) {
///             ctx.pushId(&f);                  // widgets with the same label on different rows
///             loom::tableNextColumn(ctx); loom::text(ctx, f.name);
///             loom::tableNextColumn(ctx); loom::text(ctx, f.size);
///             ctx.popId();
///         }
///         loom::endTable(ctx);
///     }
///
/// tableNextColumn() moves to the next cell and starts a new row after the last column.
/// Each cell pushes its column index as an id, so the same label in different columns is fine;
/// rows need their own pushId(). Returns false only for an empty column list.
/// For long tables, combine with ListClipper (rows have a uniform height unless a cell is taller).
[[nodiscard]] bool beginTable(Context& ctx, std::string_view id, std::span<const TableColumn> columns, const TableOptions& options = {});
void tableNextRow(Context& ctx);
bool tableNextColumn(Context& ctx);
void endTable(Context& ctx);
/// The current sort order of the table being built.
[[nodiscard]] TableSort tableSort(Context& ctx);

} // namespace loom
