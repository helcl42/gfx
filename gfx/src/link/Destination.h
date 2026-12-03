#ifndef GFX_LINK_DESTINATION_H
#define GFX_LINK_DESTINATION_H

#include "link/Link.h"
#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace gfx::link {

// A link's destination side: writes bytes through a ring of upload buffers
class Destination {
public:
    static GfxResult create(const Side& side, const WriteStep& step, uint64_t size, uint32_t uploadCount, std::unique_ptr<Destination>& outDestination);

    Destination(const Destination&) = delete;
    Destination& operator=(const Destination&) = delete;
    ~Destination();

    GfxResult write(const uint8_t* bytes, const Semaphores& waits, const Semaphores& signals, GfxFence fence);

private:
    struct Upload {
        GfxBuffer buffer{};
        GfxCommandEncoder encoder{};
        GfxFence fence{};
        bool copying{};
    };

    Destination(const Side& side, const WriteStep& step, uint64_t size);

    Side m_side;
    WriteStep m_step;
    uint64_t m_size;
    std::vector<Upload> m_uploads;
    uint32_t m_next{};
};

} // namespace gfx::link

#endif // GFX_LINK_DESTINATION_H
