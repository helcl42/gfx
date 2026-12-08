#include "Download.h"

#include <optional>
#include <span>
#include <utility>

namespace gfx::backend::remote::server::links {

Download::Download(wire::Connection& connection, wire::Answer& answer, waits::Watcher& watcher, uint32_t readbackCount)
    : m_connection(connection)
    , m_answer(answer)
    , m_watcher(watcher)
    , m_readbackCount(readbackCount)
{
}

GfxResult Download::create(wire::Connection& connection, wire::Answer& answer, waits::Watcher& watcher, const gfx::link::Side& side, codec::Encoding encoding, const codec::Layout& layout, uint32_t readbackCount, std::unique_ptr<Download>& outDownload)
{
    std::unique_ptr<Download> download(new Download(connection, answer, watcher, readbackCount));
    const GfxResult result = codec::EncodingSource::create(side, encoding, layout, readbackCount, download->m_source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outDownload = std::move(download);
    return GFX_RESULT_SUCCESS;
}

void Download::read(const gfx::link::Region& region, const gfx::link::Semaphores& waits)
{
    if (m_reads.size() == m_readbackCount) {
        // Only a client with more reads on their way than there are readbacks gets here
        const GfxResult waited = m_reads.front().watch->await();
        finishOldest(waited);
    }
    uint32_t readback = 0;
    const GfxResult result = m_source->read(region, waits, readback);
    if (result != GFX_RESULT_SUCCESS) {
        m_answer.reply(result);
        return;
    }
    m_reads.push_back({ m_answer.defer(), readback, m_watcher.watchFence(m_source->fence(readback), transport::NO_DEADLINE) });
}

void Download::poll()
{
    while (!m_reads.empty()) {
        const std::optional<GfxResult> result = m_reads.front().watch->result();
        if (!result) {
            return;
        }
        finishOldest(*result);
    }
}

void Download::cancel(GfxResult result)
{
    for (const PendingRead& read : m_reads) {
        m_connection.sendReply(read.request, result, [](protocol::Writer&) {});
    }
    m_reads.clear();
}

void Download::finishOldest(GfxResult result)
{
    const PendingRead read = std::move(m_reads.front());
    m_reads.pop_front();
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        result = m_source->encode(read.readback, encoded);
    }
    m_connection.sendReply(read.request, result, [&](protocol::Writer& writer) { writer.bytes(encoded.data(), encoded.size()); });
    m_source->release(read.readback);
}

} // namespace gfx::backend::remote::server::links
