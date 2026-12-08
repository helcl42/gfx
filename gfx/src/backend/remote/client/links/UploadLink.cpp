#include "UploadLink.h"

#include "../Calls.h"
#include "../Objects.h"

#include <span>

namespace gfx::backend::remote::client::links {

UploadLink::UploadLink(wire::Connection& connection, const gfx::link::LinkInfo& info)
    : Link(connection, info)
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
    std::unique_ptr<UploadLink> link(new UploadLink(device->connection, info));
    // One readback buffer: each upload waits for its read
    GfxResult result = codec::EncodingSource::create(info.source, encoding, layout, 1, link->m_source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    // The server writes each transfer's region from its own staging buffer
    result = post<protocol::Command::DeviceCreateUploadLink>(link->m_connection, device->id, link->m_id, info.destination.queue, encoding, layout, info.writesInFlight);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outLink = std::move(link);
    return GFX_RESULT_SUCCESS;
}

GfxResult UploadLink::run(const gfx::link::Transfer& transfer)
{
    uint32_t readback = 0;
    GfxResult result = m_source->read(transfer.read, transfer.waits, readback);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxFenceWait(m_source->fence(readback), GFX_TIMEOUT_INFINITE);
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        result = m_source->encode(readback, encoded);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = post<protocol::Command::DeviceLinkUpload>(m_connection, m_id, transfer.write, transfer.destinationWaits, transfer.signals, transfer.fence, protocol::Bytes{ encoded.data(), encoded.size() });
    }
    const GfxResult released = m_source->release(readback);
    return result == GFX_RESULT_SUCCESS ? released : result;
}

} // namespace gfx::backend::remote::client::links
