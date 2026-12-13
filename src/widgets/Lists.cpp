#include "loom/widgets/Lists.hpp"

#include "WidgetsInternal.hpp"

namespace loom {
using namespace detail;

ListClipper::ListClipper(Context& ctx, int count, float itemHeight)
    : m_ctx(ctx), m_count(std::max(0, count)), m_pitch(std::max(0.0f, itemHeight)) {}

ListClipper::~ListClipper() {
    if (m_phase != Phase::Start && m_phase != Phase::Done) finish();
}

bool ListClipper::step() {
    switch (m_phase) {
    case Phase::Start:
        m_startY = m_ctx.cursor().y;
        if (m_count == 0) {
            m_phase = Phase::Done;
            return false;
        }
        if (m_pitch > 0.0f) {
            showVisible(0);
            m_phase = Phase::Range;
            return true;
        }
        m_start = 0;
        m_end = 1;
        m_phase = Phase::Measure;
        return true;
    case Phase::Measure:
        tableClipperFlush(m_ctx);
        m_pitch = m_ctx.cursor().y - m_startY;
        if (m_pitch <= 0.0f) m_pitch = m_ctx.frameHeight();
        showVisible(1);
        if (m_start >= m_end) {
            finish();
            return false;
        }
        m_phase = Phase::Range;
        return true;
    case Phase::Range:
        finish();
        return false;
    case Phase::Done: break;
    }
    return false;
}

void ListClipper::showVisible(int from) {
    const Rect vis = m_ctx.visibleRegion();
    const int first = static_cast<int>(std::floor((vis.min.y - m_startY) / m_pitch));
    const int last = static_cast<int>(std::ceil((vis.max.y - m_startY) / m_pitch));
    m_start = std::clamp(first, std::min(from, m_count), m_count);
    m_end = std::clamp(last, m_start, m_count);
    tableClipperFlush(m_ctx);
    m_ctx.setCursorY(m_startY + static_cast<float>(m_start) * m_pitch);
    tableClipperSkip(m_ctx, m_start - 1);
}

void ListClipper::finish() {
    tableClipperFlush(m_ctx);
    m_ctx.setCursorY(m_startY + static_cast<float>(m_count) * m_pitch);
    tableClipperSkip(m_ctx, m_count - 1);
    m_start = m_end = m_count;
    m_phase = Phase::Done;
}

} // namespace loom
