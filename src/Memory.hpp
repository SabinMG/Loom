#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

namespace loom::detail {

/// Bump allocator for data that lives exactly one frame (formatted strings, scratch text).
/// Memory comes in fixed-size blocks that are kept across frames, so after warm-up a frame
/// performs no heap allocation. Requests larger than a block get a dedicated block, which is
/// released at the next reset.
class FrameArena {
public:
    explicit FrameArena(std::size_t blockSize = 64 * 1024) : m_blockSize(blockSize) {}

    char* allocate(std::size_t bytes, std::size_t align = alignof(std::max_align_t)) {
        if (bytes == 0) bytes = 1;
        if (bytes > m_blockSize) {
            m_oversized.push_back(std::make_unique<char[]>(bytes));
            return m_oversized.back().get();
        }
        while (m_current < m_blocks.size()) {
            const std::size_t offset = (m_offset + align - 1) & ~(align - 1);
            if (offset + bytes <= m_blockSize) {
                m_offset = offset + bytes;
                return m_blocks[m_current].get() + offset;
            }
            ++m_current;
            m_offset = 0;
        }
        m_blocks.push_back(std::make_unique<char[]>(m_blockSize));
        m_current = m_blocks.size() - 1;
        m_offset = bytes;
        return m_blocks.back().get();
    }

    /// Frees everything allocated since the last reset (keeps the regular blocks).
    void reset() {
        m_current = 0;
        m_offset = 0;
        m_oversized.clear();
    }

    [[nodiscard]] std::size_t blockCount() const noexcept { return m_blocks.size(); }

private:
    std::size_t m_blockSize;
    std::vector<std::unique_ptr<char[]>> m_blocks;
    std::vector<std::unique_ptr<char[]>> m_oversized;
    std::size_t m_current = 0;
    std::size_t m_offset = 0;
};

} // namespace loom::detail
