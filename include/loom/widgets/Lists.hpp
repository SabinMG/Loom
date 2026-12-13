#pragma once
// Long lists: ListClipper submits only the visible items.

#include "loom/Context.hpp"

namespace loom {

/// Submits only the items of a long, uniform list that are visible, and skips the space of
/// the rest so scrolling still covers the whole list:
///
///     loom::ListClipper clipper(ctx, int(lines.size()));
///     while (clipper.step())
///         for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i)
///             loom::text(ctx, lines[i]);
///
/// The first step shows item 0 to measure the item height (unless `itemHeight` is given); the
/// next shows the visible range. Works inside windows, child regions, panels and tables.
class ListClipper {
public:
    /// `itemHeight`: distance from one item to the next in physical pixels, including spacing
    /// (0 = measure the first item).
    ListClipper(Context& ctx, int count, float itemHeight = 0.0f);
    ~ListClipper();
    ListClipper(const ListClipper&) = delete;
    ListClipper& operator=(const ListClipper&) = delete;

    /// Moves to the next range to submit; false when the list is done.
    [[nodiscard]] bool step();
    [[nodiscard]] int displayStart() const noexcept { return m_start; }
    [[nodiscard]] int displayEnd() const noexcept { return m_end; }
    [[nodiscard]] float itemHeight() const noexcept { return m_pitch; }

private:
    enum class Phase : unsigned char { Start, Measure, Range, Done };
    void showVisible(int from);
    void finish();

    Context& m_ctx;
    int m_count;
    float m_pitch;
    float m_startY = 0.0f;
    int m_start = 0, m_end = 0;
    Phase m_phase = Phase::Start;
};

} // namespace loom
