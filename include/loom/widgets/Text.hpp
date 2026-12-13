#pragma once
// Text: labels, wrapped text, separators.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Text -----------------------------------------------------------------------------------
void text(Context& ctx, std::string_view text);
void textColored(Context& ctx, Color color, std::string_view text);
void textDim(Context& ctx, std::string_view text);
/// Wraps at word boundaries to the available width.
void textWrapped(Context& ctx, std::string_view text);
/// "Label    value" on one line, value in the control column.
void labelValue(Context& ctx, std::string_view label, std::string_view value);
void separator(Context& ctx);
/// Separator with a caption at the left.
void separatorText(Context& ctx, std::string_view text);

} // namespace loom
