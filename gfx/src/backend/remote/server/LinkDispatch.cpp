#include "Server.h"

#include "Decoder.h"
#include "Dispatch.h"

#include <limits>
#include <span>

namespace gfx::backend::remote::server {

namespace {

    gfx::link::Semaphores readSemaphores(Decoder& decoder, protocol::Reader& reader)
    {
        gfx::link::Semaphores semaphores{};
        semaphores.count = reader.value<uint32_t>();
        decoder.handles(semaphores.semaphores, semaphores.count);
        decoder.optionalValues(semaphores.values, semaphores.count);
        return semaphores;
    }

} // namespace

template <typename D>
bool Server::decodeStep(protocol::Reader& reader, gfx::link::Step& step)
{
    D copy{};
    const D* decoded = nullptr;
    if (!decode(reader, copy, decoded) || !decoded) {
        return false;
    }
    step = copy;
    return true;
}

void Server::createLink(protocol::Reader& reader)
{
    const auto deviceId = reader.value<uint64_t>();
    const auto id = reader.value<uint64_t>();
    const auto download = reader.value<bool>();
    const auto queue = object<GfxQueue>(reader);
    const auto encoding = reader.value<codec::FrameEncoding>();
    const auto size = reader.value<uint64_t>();
    const auto count = reader.value<uint32_t>();
    gfx::link::Step step;
    bool decoded = false;
    switch (reader.value<uint8_t>()) {
    case 0:
        decoded = decodeStep<GfxCopyBufferToBufferDescriptor>(reader, step);
        break;
    case 1:
        decoded = decodeStep<GfxCopyBufferToTextureDescriptor>(reader, step);
        break;
    case 2:
        decoded = decodeStep<GfxCopyTextureToBufferDescriptor>(reader, step);
        break;
    default:
        reader.fail();
        return;
    }
    // Already reported
    if (!decoded) {
        return;
    }
    const auto device = m_objects.get<GfxDevice>(deviceId);
    if (!device || !queue || count == 0 || size == 0 || size > std::numeric_limits<uint32_t>::max()) {
        check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }

    LinkSide& link = m_links[id];
    m_objects.put(id, deviceId, &link, [this, id] { releaseLink(id); });
    const gfx::link::Side side{ device, queue };
    const codec::FrameLayout layout{ static_cast<uint32_t>(size), 1, static_cast<uint32_t>(size), GFX_FORMAT_UNDEFINED };
    GfxResult result = GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    if (download) {
        link.encoder = codec::createFrameEncoder(encoding, layout);
        link.readbackCount = count;
        if (link.encoder) {
            result = gfx::link::Source::create(side, step, size, count, link.source);
        }
    } else {
        link.decoder = codec::createFrameDecoder(encoding, layout);
        link.bytes.resize(size);
        if (link.decoder) {
            result = gfx::link::Destination::create(side, step, size, count, link.destination);
        }
    }
    if (!check(result)) {
        m_objects.erase(id);
        releaseLink(id);
    }
}

void Server::releaseLink(uint64_t id)
{
    const auto it = m_links.find(id);
    if (it == m_links.end()) {
        return;
    }
    for (const PendingRead& read : it->second.reads) {
        sendReply(read.request, GFX_RESULT_ERROR_NOT_FOUND, [](protocol::Writer&) {});
    }
    m_links.erase(it);
}

void Server::transferLink(protocol::Reader& reader)
{
    const auto it = m_links.find(reader.value<uint64_t>());
    if (it == m_links.end()) {
        check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    LinkSide& link = it->second;
    Decoder decoder(reader, m_arena, m_objects);

    if (link.source) {
        const gfx::link::Semaphores waits = readSemaphores(decoder, reader);
        if (!reader.ok() || decoder.unknown()) {
            check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return;
        }
        if (link.reads.size() == link.readbackCount) {
            // Only a client over its transfersInFlight gets here
            finishRead(link, gfxFenceWait(link.source->fence(link.reads.front().readback), GFX_TIMEOUT_INFINITE));
        }
        uint32_t readback = 0;
        const GfxResult result = link.source->read(waits, readback);
        if (result != GFX_RESULT_SUCCESS) {
            reply(result);
            return;
        }
        link.reads.push_back({ m_request, readback });
        m_request = 0;
        return;
    }

    const gfx::link::Semaphores waits = readSemaphores(decoder, reader);
    const gfx::link::Semaphores signals = readSemaphores(decoder, reader);
    const auto fence = object<GfxFence>(reader);
    const auto size = reader.value<uint64_t>();
    const uint8_t* encoded = reader.view(size);
    if (!reader.ok() || decoder.unknown() || !link.decoder->decode(encoded, size, link.bytes.data())) {
        check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    check(link.destination->write(link.bytes.data(), waits, signals, fence));
}

void Server::finishRead(LinkSide& link, GfxResult result)
{
    const PendingRead read = link.reads.front();
    link.reads.pop_front();
    const uint8_t* bytes = nullptr;
    if (result == GFX_RESULT_SUCCESS) {
        result = link.source->map(read.readback, bytes);
    }
    // Before release: an encoding may return the mapped bytes
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        encoded = link.encoder->encode(bytes);
    }
    sendReply(read.request, result, [&](protocol::Writer& writer) { writer.bytes(encoded.data(), encoded.size()); });
    link.source->release(read.readback);
}

bool Server::dispatchLink(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateLink:
        createLink(reader);
        return true;
    case protocol::Command::DeviceLinkDestroy: {
        const auto id = reader.value<uint64_t>();
        m_objects.erase(id);
        releaseLink(id);
        return true;
    }
    case protocol::Command::DeviceLinkTransfer:
        transferLink(reader);
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
