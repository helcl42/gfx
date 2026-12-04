#ifndef GFX_LINK_LINK_H
#define GFX_LINK_LINK_H

#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <optional>

namespace gfx::link {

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
    // The shapes a texture a transfer names in their place must have; none for a buffer
    std::optional<GfxTextureInfo> sourceTexture;
    std::optional<GfxTextureInfo> destinationTexture;
    Side source;
    Side destination;
    GfxImageEncoding encoding;
    uint32_t transfersInFlight;
};

// One transfer: the regions it reads and writes, what it waits on and what it signals
struct Transfer {
    Region read;
    Region write;
    Semaphores waits; // on the source device
    Semaphores destinationWaits;
    Semaphores signals;
    GfxFence fence;
};

// What a GfxDeviceLink points to
class Link {
public:
    virtual ~Link() = default;

    // The link's own regions, or the same ones of the resources chained to the descriptor
    GfxResult transfer(const GfxDeviceLinkTransferDescriptor& descriptor);

protected:
    explicit Link(const LinkInfo& info);

    virtual GfxResult run(const Transfer& transfer) = 0;

private:
    const Region m_read;
    const Region m_write;
    const std::optional<GfxTextureInfo> m_sourceTexture;
    const std::optional<GfxTextureInfo> m_destinationTexture;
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
