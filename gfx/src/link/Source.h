#ifndef GFX_LINK_SOURCE_H
#define GFX_LINK_SOURCE_H

#include "link/Link.h"
#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace gfx::link {

// A link's source side: reads into a ring of readback buffers, each mappable from its fence until released
class Source {
public:
    static GfxResult create(const Side& side, uint64_t size, uint32_t readbackCount, std::unique_ptr<Source>& outSource);

    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;
    ~Source();

    // Copies what step names into the next readback buffer; fails while that one is unreleased
    GfxResult read(const ReadStep& step, const Semaphores& waits, uint32_t& outReadback);
    GfxFence fence(uint32_t readback) const;
    GfxResult map(uint32_t readback, const uint8_t*& outBytes);
    GfxResult release(uint32_t readback);

private:
    struct Readback {
        GfxBuffer buffer{};
        GfxCommandEncoder encoder{};
        GfxFence fence{};
        bool reading{};
        bool mapped{};
    };

    Source(const Side& side, uint64_t size);

    Side m_side;
    uint64_t m_size;
    std::vector<Readback> m_readbacks;
    uint32_t m_next{};
};

} // namespace gfx::link

#endif // GFX_LINK_SOURCE_H
