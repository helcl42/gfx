#include "DownloadLink.h"

#include "../Calls.h"
#include "../Objects.h"

#include <span>

namespace gfx::backend::remote::client::links {

DownloadLink::DownloadLink(wire::Connection& connection, const gfx::link::LinkInfo& info)
    : Link(connection, info)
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
    std::unique_ptr<DownloadLink> link(new DownloadLink(device->connection, info));
    GfxResult result = codec::DecodingDestination::create(info.destination, encoding, layout, info.writesInFlight, link->m_destination);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    // The server reads each transfer's region into a staging buffer, one at a time: a transfer waits for its bytes
    result = post<protocol::Command::DeviceCreateDownloadLink>(link->m_connection, device->id, link->m_id, info.source.queue, encoding, layout, 1u);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outLink = std::move(link);
    return GFX_RESULT_SUCCESS;
}

GfxResult DownloadLink::run(const gfx::link::Transfer& transfer)
{
    const uint32_t read = request<protocol::Command::DeviceLinkDownload>(m_connection, m_id, transfer.read, transfer.waits);
    return m_connection.receiveBytes(read, [&](std::span<const uint8_t> encoded) {
        return m_destination->write(encoded, transfer.write, transfer.destinationWaits, transfer.signals, transfer.fence);
    });
}

} // namespace gfx::backend::remote::client::links
