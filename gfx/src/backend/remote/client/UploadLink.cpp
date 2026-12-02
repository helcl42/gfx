#include "UploadLink.h"

#include "Calls.h"
#include "Objects.h"

#include <span>

namespace gfx::backend::remote::client {

UploadLink::UploadLink(Connection& connection)
    : Link(connection)
{
}

GfxResult UploadLink::create(const gfx::link::LinkInfo& info, std::unique_ptr<gfx::link::Link>& outLink)
{
    codec::Encoding encoding{};
    codec::Layout layout{};
    if (!describe(info, encoding, layout)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    auto* device = toObject<Device>(info.destination.device);
    std::unique_ptr<UploadLink> link(new UploadLink(device->connection));
    link->m_encoder = codec::createEncoder(encoding, layout);
    if (!link->m_encoder) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    // One readback buffer: each upload waits for its read
    GfxResult result = gfx::link::Source::create(info.source, info.plan.read, layout.size, 1, link->m_source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    // The server writes with its step, from a staging buffer of its own
    result = post<protocol::Command::DeviceCreateUploadLink>(link->m_connection, device->id, link->m_id, info.destination.queue, encoding, layout, info.transfersInFlight, info.plan.write);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outLink = std::move(link);
    return GFX_RESULT_SUCCESS;
}

GfxResult UploadLink::transfer(const GfxDeviceLinkTransferDescriptor& descriptor)
{
    uint32_t readback = 0;
    GfxResult result = m_source->read({ descriptor.waitSemaphores, descriptor.waitValues, descriptor.waitSemaphoreCount }, readback);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxFenceWait(m_source->fence(readback), GFX_TIMEOUT_INFINITE);
    const uint8_t* bytes = nullptr;
    if (result == GFX_RESULT_SUCCESS) {
        result = m_source->map(readback, bytes);
    }
    // Before release: an encoding may return the mapped bytes
    if (result == GFX_RESULT_SUCCESS) {
        const std::span<const uint8_t> encoded = m_encoder->encode(bytes);
        result = post<protocol::Command::DeviceLinkUpload>(m_connection, m_id,
            gfx::link::Semaphores{ descriptor.destinationWaitSemaphores, descriptor.destinationWaitValues, descriptor.destinationWaitSemaphoreCount },
            gfx::link::Semaphores{ descriptor.signalSemaphores, descriptor.signalValues, descriptor.signalSemaphoreCount }, descriptor.signalFence,
            protocol::Bytes{ encoded.data(), encoded.size() });
    }
    const GfxResult released = m_source->release(readback);
    return result == GFX_RESULT_SUCCESS ? released : result;
}

} // namespace gfx::backend::remote::client
