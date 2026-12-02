#include "Links.h"

#include <algorithm>
#include <cstddef>
#include <span>

namespace gfx::backend::remote::server {

namespace {

    bool describesLink(GfxDevice device, GfxQueue queue, uint32_t count, const codec::Layout& layout)
    {
        return device && queue && count > 0 && layout.size > 0;
    }

} // namespace

Links::Links(ObjectTable& objects, Connection& connection, Answer& answer)
    : m_objects(objects)
    , m_connection(connection)
    , m_answer(answer)
{
}

void Links::createDownload(uint64_t deviceId, uint64_t id, GfxQueue queue, codec::Encoding encoding, codec::Layout layout, uint32_t count, gfx::link::Step step)
{
    const auto device = m_objects.get<GfxDevice>(deviceId);
    if (!describesLink(device, queue, count, layout)) {
        m_answer.check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }

    Download& link = m_downloads[id];
    m_objects.put(id, deviceId, &link, [this, id] { releaseDownload(id); });
    link.encoder = codec::createEncoder(encoding, layout);
    link.readbackCount = count;
    GfxResult result = GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    if (link.encoder) {
        result = gfx::link::Source::create({ device, queue }, step, layout.size, count, link.source);
    }
    if (!m_answer.check(result)) {
        m_objects.erase(id);
        releaseDownload(id);
    }
}

void Links::createUpload(uint64_t deviceId, uint64_t id, GfxQueue queue, codec::Encoding encoding, codec::Layout layout, uint32_t count, gfx::link::Step step)
{
    const auto device = m_objects.get<GfxDevice>(deviceId);
    if (!describesLink(device, queue, count, layout)) {
        m_answer.check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }

    Upload& link = m_uploads[id];
    m_objects.put(id, deviceId, &link, [this, id] { releaseUpload(id); });
    link.decoder = codec::createDecoder(encoding, layout);
    GfxResult result = GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    if (link.decoder) {
        result = gfx::link::Destination::create({ device, queue }, step, layout.size, count, link.destination);
    }
    if (!m_answer.check(result)) {
        m_objects.erase(id);
        releaseUpload(id);
    }
}

void Links::releaseDownload(uint64_t id)
{
    const auto it = m_downloads.find(id);
    if (it == m_downloads.end()) {
        return;
    }
    for (const PendingRead& read : it->second.reads) {
        m_connection.sendReply(read.request, GFX_RESULT_ERROR_NOT_FOUND, [](protocol::Writer&) {});
    }
    m_downloads.erase(it);
}

void Links::releaseUpload(uint64_t id)
{
    m_uploads.erase(id);
}

void Links::destroy(uint64_t id)
{
    m_objects.erase(id);
    releaseDownload(id);
    releaseUpload(id);
}

void Links::download(uint64_t id, gfx::link::Semaphores waits)
{
    const auto it = m_downloads.find(id);
    if (it == m_downloads.end()) {
        m_answer.reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    Download& link = it->second;
    if (link.reads.size() == link.readbackCount) {
        // Only a client over its transfersInFlight gets here
        finishRead(link, gfxFenceWait(link.source->fence(link.reads.front().readback), GFX_TIMEOUT_INFINITE));
    }
    uint32_t readback = 0;
    const GfxResult result = link.source->read(waits, readback);
    if (result != GFX_RESULT_SUCCESS) {
        m_answer.reply(result);
        return;
    }
    link.reads.push_back({ m_answer.defer(), readback });
}

GfxResult Links::upload(uint64_t id, gfx::link::Semaphores waits, gfx::link::Semaphores signals, GfxFence fence, protocol::Bytes encoded)
{
    const auto it = m_uploads.find(id);
    if (it == m_uploads.end() || !encoded.data) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    Upload& link = it->second;
    const std::span<const uint8_t> bytes(static_cast<const uint8_t*>(encoded.data), static_cast<size_t>(encoded.size));
    const std::span<const uint8_t> decoded = link.decoder->decode(bytes);
    if (decoded.empty()) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return link.destination->write(decoded.data(), waits, signals, fence);
}

bool Links::pending() const
{
    return std::any_of(m_downloads.begin(), m_downloads.end(), [](const auto& entry) { return !entry.second.reads.empty(); });
}

void Links::poll()
{
    for (auto& [id, link] : m_downloads) {
        while (!link.reads.empty()) {
            const GfxResult result = gfxFenceWait(link.source->fence(link.reads.front().readback), 0);
            if (result == GFX_RESULT_TIMEOUT) {
                break;
            }
            finishRead(link, result);
        }
    }
}

GfxFence Links::pendingReadFence() const
{
    for (const auto& [id, link] : m_downloads) {
        if (!link.reads.empty()) {
            return link.source->fence(link.reads.front().readback);
        }
    }
    return nullptr;
}

void Links::finishRead(Download& link, GfxResult result)
{
    const PendingRead read = link.reads.front();
    link.reads.pop_front();
    const uint8_t* bytes = nullptr;
    if (result == GFX_RESULT_SUCCESS) {
        result = link.source->map(read.readback, bytes);
    }
    m_connection.sendEncoded(read.request, result, *link.encoder, bytes);
    link.source->release(read.readback);
}

} // namespace gfx::backend::remote::server
