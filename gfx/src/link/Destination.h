#ifndef GFX_LINK_DESTINATION_H
#define GFX_LINK_DESTINATION_H

#include "link/Link.h"
#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>

namespace gfx::link {

// A link's destination side: copies bytes into the region from an upload buffer
class Destination {
public:
    // A ring of uploadCount mapped buffers, each refilled once its copy finishes. WebGPU writes one buffer through its
    // queue, which orders it after earlier copies: nothing waits or maps, which a browser does only from its event loop
    static GfxResult create(const Side& side, const Region& region, uint64_t size, uint32_t uploadCount, std::unique_ptr<Destination>& outDestination);

    Destination(const Destination&) = delete;
    Destination& operator=(const Destination&) = delete;
    virtual ~Destination() = default;

    virtual GfxResult write(const uint8_t* bytes, const Semaphores& waits, const Semaphores& signals, GfxFence fence) = 0;

protected:
    Destination() = default;
};

} // namespace gfx::link

#endif // GFX_LINK_DESTINATION_H
