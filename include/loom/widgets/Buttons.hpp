#pragma once
// Buttons and toggles: button, checkbox, radio, switch, segmented, selectable.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Buttons & toggles ----------------------------------------------------------------------
struct ButtonOptions {
    Vec2 size{};        ///< physical pixels; 0 = fill width / frame height
    bool primary = false; ///< accent-coloured
    bool enabled = true;  ///< false = as if inside Context::beginDisabled()
};
bool button(Context& ctx, std::string_view label, const ButtonOptions& options = {});
bool checkbox(Context& ctx, std::string_view label, bool& value);
/// Sets `value = option` when clicked.
bool radioButton(Context& ctx, std::string_view label, int& value, int option);
/// An on/off switch with the label on the left.
bool toggleSwitch(Context& ctx, std::string_view label, bool& value);
/// A row of mutually exclusive buttons (Local | Global).
bool segmented(Context& ctx, std::string_view label, std::span<const std::string_view> items, int& value);
/// A clickable row; `selected` draws the highlight. Returns true when clicked.
bool selectable(Context& ctx, std::string_view label, bool selected = false);

} // namespace loom
