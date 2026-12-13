#pragma once
// Single-line text input.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Text input -----------------------------------------------------------------------------
struct InputTextOptions {
    std::string_view hint;   ///< shown dimmed while empty
    bool password = false;   ///< draw bullets
    std::size_t maxLength = 0; ///< bytes; 0 = unlimited
};
/// Single-line editor: caret, selection, clipboard, word jumps, undo-to-start with Esc.
/// Writes `value` live and returns true on every change.
bool inputText(Context& ctx, std::string_view label, std::string& value, const InputTextOptions& options = {});
struct InputTextMultilineOptions {
    float height = 0.0f;       ///< logical pixels; 0 = six lines
    std::string_view hint;     ///< shown dimmed while empty
    std::size_t maxLength = 0; ///< bytes; 0 = unlimited
    bool readOnly = false;     ///< select and copy only
};
/// Multi-line editor: Enter inserts a line break; arrows, Home/End (Ctrl: whole text),
/// PageUp/PageDown, selection, clipboard and word jumps. Lines are not wrapped: the text scrolls
/// both ways (mouse wheel, Shift+wheel sideways). Escape leaves the field and keeps the text.
/// Writes `value` live and returns true on every change.
bool inputTextMultiline(Context& ctx, std::string_view label, std::string& value, const InputTextMultilineOptions& options = {});
/// True on the frame the last inputText lost focus with Enter.
[[nodiscard]] bool inputTextSubmitted(Context& ctx);

} // namespace loom
