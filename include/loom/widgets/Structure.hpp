#pragma once
// Structure: collapsing headers, tree nodes, tab bars, child regions.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Structure ------------------------------------------------------------------------------
/// Full-width header that shows or hides what follows. Remembers its state.
bool collapsingHeader(Context& ctx, std::string_view label, bool defaultOpen = false);
/// Expandable tree row; its children are indented. Call endTreeNode() only when it returns
/// true (the node is open).
[[nodiscard]] bool beginTreeNode(Context& ctx, std::string_view label, bool defaultOpen = false);
void endTreeNode(Context& ctx);
/// Tabs: `if (beginTabBar(ctx, "tabs")) { if (tabItem(ctx, "A")) {...} ...; endTabBar(ctx); }`
/// beginTabBar() always returns true. tabItem() returns true for the selected tab (no end call).
bool beginTabBar(Context& ctx, std::string_view id);
bool tabItem(Context& ctx, std::string_view label);
void endTabBar(Context& ctx);
/// A scrolling sub-region `height` logical pixels tall (0 = rest of the window).
/// Always returns true.
bool beginChild(Context& ctx, std::string_view id, float heightLogical = 0.0f);
void endChild(Context& ctx);

} // namespace loom
