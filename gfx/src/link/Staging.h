#ifndef GFX_LINK_STAGING_H
#define GFX_LINK_STAGING_H

#include "link/Link.h"

#include <gfx/gfx.h>

#include <cstdint>

// Helpers both sides of a link use
namespace gfx::link {

// Buffer copies move whole 4-byte words
uint64_t stagingSize(uint64_t size);

GfxResult createStaging(GfxDevice device, uint64_t size, GfxBufferUsageFlags usage, GfxMemoryPropertyFlags memoryProperties, GfxBuffer& outBuffer);
GfxResult createEncoder(const Side& side, GfxCommandEncoder& outEncoder);
GfxResult createFence(GfxDevice device, GfxFence& outFence);

// Waits block the transfer stage
GfxResult submit(GfxQueue queue, GfxCommandEncoder encoder, const Semaphores& waits, const Semaphores& signals, GfxFence fence);
GfxResult waitAndReset(GfxFence fence);

} // namespace gfx::link

#endif // GFX_LINK_STAGING_H
