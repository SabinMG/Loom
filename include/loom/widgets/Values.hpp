#pragma once
// Values: sliders, drag fields, progress bar, colour editor.

#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>

#include "loom/Context.hpp"

namespace loom {

// --- Values ---------------------------------------------------------------------------------
struct SliderOptions {
    int precision = 2; ///< decimals shown; the value snaps to them (-1 = show 2, no snapping)
};
/// Drag the handle, or click anywhere on the track to jump there. Returns true when changed.
bool sliderFloat(Context& ctx, std::string_view label, float& value, float min, float max, const SliderOptions& options = {});
bool sliderInt(Context& ctx, std::string_view label, int& value, int min, int max);

struct DragOptions {
    float speed = 0.01f; ///< value change per logical pixel (Shift: ×0.1)
    float min = -std::numeric_limits<float>::infinity();
    float max = std::numeric_limits<float>::infinity();
    int precision = 3;   ///< decimals shown
};
struct DragIntOptions {
    float speed = 0.1f;
    int min = std::numeric_limits<int>::min();
    int max = std::numeric_limits<int>::max();
};
/// Drag horizontally to change. Returns true when changed.
bool dragFloat(Context& ctx, std::string_view label, float& value, const DragOptions& options = {});
bool dragInt(Context& ctx, std::string_view label, int& value, const DragIntOptions& options = {});
/// Vector fields: one drag field per component (X Y Z W markers), on one line. After the call
/// the item-state queries describe the component being dragged, so undo works per drag.
bool dragFloatN(Context& ctx, std::string_view label, std::span<float> values, const DragOptions& options = {});
bool dragIntN(Context& ctx, std::string_view label, std::span<int> values, const DragIntOptions& options = {});
inline bool dragFloat2(Context& ctx, std::string_view label, std::span<float, 2> v, const DragOptions& o = {}) { return dragFloatN(ctx, label, v, o); }
inline bool dragFloat3(Context& ctx, std::string_view label, std::span<float, 3> v, const DragOptions& o = {}) { return dragFloatN(ctx, label, v, o); }
inline bool dragFloat4(Context& ctx, std::string_view label, std::span<float, 4> v, const DragOptions& o = {}) { return dragFloatN(ctx, label, v, o); }
inline bool dragInt2(Context& ctx, std::string_view label, std::span<int, 2> v, const DragIntOptions& o = {}) { return dragIntN(ctx, label, v, o); }
inline bool dragInt3(Context& ctx, std::string_view label, std::span<int, 3> v, const DragIntOptions& o = {}) { return dragIntN(ctx, label, v, o); }
inline bool dragInt4(Context& ctx, std::string_view label, std::span<int, 4> v, const DragIntOptions& o = {}) { return dragIntN(ctx, label, v, o); }
/// `fraction` 0..1; `overlay` empty = percentage.
void progressBar(Context& ctx, float fraction, std::string_view overlay = {});
/// Swatch plus R G B (A) sliders, components 0..1. `alpha` may be null.
bool colorEdit(Context& ctx, std::string_view label, std::span<float, 3> rgb, float* alpha = nullptr);

} // namespace loom
