#pragma once
// Choices: combo box, list box.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Choices --------------------------------------------------------------------------------
bool combo(Context& ctx, std::string_view label, int& current, std::span<const std::string_view> items);
/// A framed scrolling list of `visibleRows` rows.
bool listBox(Context& ctx, std::string_view label, int& current, std::span<const std::string_view> items, int visibleRows = 5);

} // namespace loom
