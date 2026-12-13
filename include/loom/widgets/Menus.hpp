#pragma once
// Menus: context menus, menu items, menu bar.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Menus (inside a popup) -----------------------------------------------------------------
/// Opens on right-click of the last item. Call endContextMenu() only when it returns true.
[[nodiscard]] bool beginContextMenu(Context& ctx, std::string_view id);
void endContextMenu(Context& ctx);
/// A row that closes its popup when clicked. `shortcut` is only displayed. `enabled = false`
/// is the same as wrapping it in Context::beginDisabled().
bool menuItem(Context& ctx, std::string_view label, std::string_view shortcut = {}, bool enabled = true);
/// A menu item with a check mark that flips `value` when picked.
bool menuCheck(Context& ctx, std::string_view label, bool& value, std::string_view shortcut = {});
void menuSeparator(Context& ctx);

// --- Menu bar -------------------------------------------------------------------------------
/// A horizontal menu bar filling `rect` (physical pixels). Always returns true.
///     if (beginMenuBar(ctx, rect)) {
///         if (beginMenu(ctx, "File")) { if (menuItem(ctx, "Quit")) quit(); endMenu(ctx); }
///         endMenuBar(ctx);
///     }
/// While one menu is open, hovering another header switches to it.
bool beginMenuBar(Context& ctx, Rect rect);
void endMenuBar(Context& ctx);
/// Call endMenu() only when it returns true.
[[nodiscard]] bool beginMenu(Context& ctx, std::string_view label);
void endMenu(Context& ctx);

} // namespace loom
