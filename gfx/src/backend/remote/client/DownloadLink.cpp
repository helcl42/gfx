#include "DownloadLink.h"

#include "Calls.h"
#include "Objects.h"

#include <span>

namespace gfx::backend::remote::client {

DownloadLink::DownloadLink(Connection& connection)
    : Link(connection)
{
}

GfxResult DownloadLink::create(const gfx::link::LinkInfo& info, std::unique_ptr<gfx::link::Link>& outLink)
{
    codec::Encoding encoding{};
    codec::Layout layout{};
    if (!describe(info, encoding, layout)) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    auto* device = toObject<Device>(info.source.device);
    std::unique_ptr<DownloadLink> link(new DownloadLink(device->connection));
    link->m_decoder = codec::createDecoder(encoding, layout);
    if (!link->m_decoder) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    GfxResult result = gfx::link::Destination::create(info.destination, info.plan.write, layout.size, info.transfersInFlight, link->m_destination);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    // The server reads with its step, into a staging buffer of its own
    result = post<protocol::Command::DeviceCreateDownloadLink>(link->m_connection, device->id, link->m_id, info.source.queue, encoding, layout, info.transfersInFlight, info.plan.read);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outLink = std::move(link);
    return GFX_RESULT_SUCCESS;
}

GfxResult DownloadLink::transfer(const GfxDeviceLinkTransferDescriptor& descriptor)
{
    const uint32_t read = request<protocol::Command::DeviceLinkDownload>(m_connection, m_id, gfx::link::Semaphores{ descriptor.waitSemaphores, descriptor.waitValues, descriptor.waitSemaphoreCount });
    std::span<const uint8_t> bytes;
    const GfxResult result = m_connection.receiveEncoded(read, *m_decoder, bytes);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return m_destination->write(bytes.data(),
        { descriptor.destinationWaitSemaphores, descriptor.destinationWaitValues, descriptor.destinationWaitSemaphoreCount },
        { descriptor.signalSemaphores, descriptor.signalValues, descriptor.signalSemaphoreCount }, descriptor.signalFence);
}

} // namespace gfx::backend::remote::client
