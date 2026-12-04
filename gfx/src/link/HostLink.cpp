#include "link/HostLink.h"

namespace gfx::link {

HostLink::HostLink(const LinkInfo& info)
    : Link(info)
{
}

GfxResult HostLink::create(const LinkInfo& info, std::unique_ptr<Link>& outLink)
{
    std::unique_ptr<HostLink> link(new HostLink(info));
    // One readback buffer: each transfer waits for its read
    GfxResult result = Source::create(info.source, info.plan.size, 1, link->m_source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = Destination::create(info.destination, info.plan.size, info.transfersInFlight, link->m_destination);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outLink = std::move(link);
    return GFX_RESULT_SUCCESS;
}

GfxResult HostLink::run(const Transfer& transfer)
{
    uint32_t readback = 0;
    const GfxResult result = m_source->read(transfer.read, transfer.waits, readback);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const GfxResult written = write(readback, transfer);
    const GfxResult released = m_source->release(readback);
    if (written != GFX_RESULT_SUCCESS) {
        return written;
    }
    return released;
}

GfxResult HostLink::write(uint32_t readback, const Transfer& transfer)
{
    GfxResult result = gfxFenceWait(m_source->fence(readback), GFX_TIMEOUT_INFINITE);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const uint8_t* bytes = nullptr;
    result = m_source->map(readback, bytes);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return m_destination->write(bytes, transfer.write, transfer.destinationWaits, transfer.signals, transfer.fence);
}

} // namespace gfx::link
