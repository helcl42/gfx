#ifndef GFX_LINK_LINK_H
#define GFX_LINK_LINK_H

#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstdint>

namespace gfx::link {

// What a GfxDeviceLink points to
class Link {
public:
    virtual ~Link() = default;

    virtual GfxResult transfer(const GfxDeviceLinkTransferDescriptor& descriptor) = 0;
};

struct Side {
    GfxDevice device;
    GfxQueue queue;
};

struct Semaphores {
    const GfxSemaphore* semaphores;
    const uint64_t* values;
    uint32_t count;
};

// A link descriptor, its copy split into a plan
struct LinkInfo {
    Plan plan;
    Side source;
    Side destination;
    GfxImageEncoding encoding;
    uint32_t transfersInFlight;
};

GfxResult describe(const GfxBufferToBufferLinkDescriptor& descriptor, LinkInfo& outInfo);
GfxResult describe(const GfxBufferToTextureLinkDescriptor& descriptor, LinkInfo& outInfo);
GfxResult describe(const GfxTextureToBufferLinkDescriptor& descriptor, LinkInfo& outInfo);
GfxResult describe(const GfxTextureToTextureLinkDescriptor& descriptor, LinkInfo& outInfo);

inline GfxDeviceLink toHandle(Link* link)
{
    return reinterpret_cast<GfxDeviceLink>(link);
}

inline Link* toLink(GfxDeviceLink link)
{
    return reinterpret_cast<Link*>(link);
}

} // namespace gfx::link

#endif // GFX_LINK_LINK_H
