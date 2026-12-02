#include "Links.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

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
    std::unique_ptr<Download> download;
    const GfxResult result = Download::create(m_connection, m_answer, { device, queue }, encoding, layout, count, download);
    if (!m_answer.check(result)) {
        return;
    }
    m_objects.put(id, deviceId, download.get(), [this, id] { releaseDownload(id); });
    m_downloads[id] = { step, std::move(download) };
}

void Links::createUpload(uint64_t deviceId, uint64_t id, GfxQueue queue, codec::Encoding encoding, codec::Layout layout, uint32_t count, gfx::link::Step step)
{
    const auto device = m_objects.get<GfxDevice>(deviceId);
    if (!describesLink(device, queue, count, layout)) {
        m_answer.check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    std::unique_ptr<codec::DecodingDestination> destination;
    const GfxResult result = codec::DecodingDestination::create({ device, queue }, step, encoding, layout, count, destination);
    if (!m_answer.check(result)) {
        return;
    }
    m_objects.put(id, deviceId, destination.get(), [this, id] { releaseUpload(id); });
    m_uploads[id] = std::move(destination);
}

void Links::releaseDownload(uint64_t id)
{
    const auto it = m_downloads.find(id);
    if (it == m_downloads.end()) {
        return;
    }
    it->second.download->cancel(GFX_RESULT_ERROR_NOT_FOUND);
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
    it->second.download->read(it->second.step, waits);
}

GfxResult Links::upload(uint64_t id, gfx::link::Semaphores waits, gfx::link::Semaphores signals, GfxFence fence, protocol::Bytes encoded)
{
    const auto it = m_uploads.find(id);
    if (it == m_uploads.end() || !encoded.data) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    const std::span<const uint8_t> bytes(static_cast<const uint8_t*>(encoded.data), static_cast<size_t>(encoded.size));
    return it->second->write(bytes, waits, signals, fence);
}

bool Links::pending() const
{
    return std::any_of(m_downloads.begin(), m_downloads.end(), [](const auto& entry) { return entry.second.download->pending(); });
}

void Links::poll()
{
    for (auto& [id, link] : m_downloads) {
        link.download->poll();
    }
}

GfxFence Links::pendingReadFence() const
{
    for (const auto& [id, link] : m_downloads) {
        if (const GfxFence fence = link.download->pendingFence()) {
            return fence;
        }
    }
    return nullptr;
}

} // namespace gfx::backend::remote::server
