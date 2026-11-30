#include "Link.h"

#include "Calls.h"
#include "Objects.h"

#include <limits>
#include <span>

namespace gfx::backend::remote::client {

Link::Link(Connection& connection)
    : m_connection(connection)
    , m_id(Connection::newId())
{
}

GfxResult Link::create(const gfx::link::LinkInfo& info, bool download, std::unique_ptr<gfx::link::Link>& outLink)
{
    const gfx::link::Side& remote = download ? info.source : info.destination;
    const gfx::link::Side& local = download ? info.destination : info.source;
    codec::FrameEncoding encoding{};
    if (!codec::linkFrameEncoding(info.encoding, encoding) || info.plan.size > std::numeric_limits<uint32_t>::max()) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    // The codecs take the bytes as one row
    const auto size = static_cast<uint32_t>(info.plan.size);
    const codec::FrameLayout layout{ size, 1, size, GFX_FORMAT_UNDEFINED };

    auto* device = toObject<Device>(remote.device);
    std::unique_ptr<Link> link(new Link(device->connection));
    GfxResult result = GFX_RESULT_SUCCESS;
    if (download) {
        link->m_decoder = codec::createFrameDecoder(encoding, layout);
        link->m_bytes.resize(size);
        result = gfx::link::Destination::create(local, info.plan.write, size, info.transfersInFlight, link->m_destination);
    } else {
        link->m_encoder = codec::createFrameEncoder(encoding, layout);
        // One readback buffer: each upload waits for its read
        result = gfx::link::Source::create(local, info.plan.read, size, 1, link->m_source);
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }

    // The server's step; the server fills in its staging buffer
    result = send<protocol::Command::DeviceCreateLink>(link->m_connection, device->id, link->m_id, download, remote.queue, encoding, info.plan.size, info.transfersInFlight,
        download ? info.plan.read : info.plan.write);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outLink = std::move(link);
    return GFX_RESULT_SUCCESS;
}

Link::~Link()
{
    send<protocol::Command::DeviceLinkDestroy>(m_connection, m_id);
}

GfxResult Link::transfer(const GfxDeviceLinkTransferDescriptor& descriptor)
{
    return m_destination ? download(descriptor) : upload(descriptor);
}

GfxResult Link::download(const GfxDeviceLinkTransferDescriptor& descriptor)
{
    const uint32_t read = request<protocol::Command::DeviceLinkDownload>(m_connection, m_id, gfx::link::Semaphores{ descriptor.waitSemaphores, descriptor.waitValues, descriptor.waitSemaphoreCount });
    const GfxResult result = m_connection.collect(read, [&](protocol::Reader& reader) {
        const size_t size = reader.remaining();
        const uint8_t* encoded = reader.view(size);
        if (!m_decoder->decode(encoded, size, m_bytes.data())) {
            reader.fail();
        }
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return m_destination->write(m_bytes.data(),
        { descriptor.destinationWaitSemaphores, descriptor.destinationWaitValues, descriptor.destinationWaitSemaphoreCount },
        { descriptor.signalSemaphores, descriptor.signalValues, descriptor.signalSemaphoreCount }, descriptor.signalFence);
}

GfxResult Link::upload(const GfxDeviceLinkTransferDescriptor& descriptor)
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
        result = send<protocol::Command::DeviceLinkUpload>(m_connection, m_id,
            gfx::link::Semaphores{ descriptor.destinationWaitSemaphores, descriptor.destinationWaitValues, descriptor.destinationWaitSemaphoreCount },
            gfx::link::Semaphores{ descriptor.signalSemaphores, descriptor.signalValues, descriptor.signalSemaphoreCount }, descriptor.signalFence,
            protocol::Bytes{ encoded.data(), encoded.size() });
    }
    const GfxResult released = m_source->release(readback);
    return result == GFX_RESULT_SUCCESS ? released : result;
}

} // namespace gfx::backend::remote::client
