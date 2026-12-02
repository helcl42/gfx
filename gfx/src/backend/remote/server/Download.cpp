#include "Download.h"

#include <span>
#include <utility>

namespace gfx::backend::remote::server {

Download::Download(Connection& connection, Answer& answer, uint32_t readbackCount)
    : m_connection(connection)
    , m_answer(answer)
    , m_readbackCount(readbackCount)
{
}

GfxResult Download::create(Connection& connection, Answer& answer, const gfx::link::Side& side, codec::Encoding encoding, const codec::Layout& layout, uint32_t readbackCount, std::unique_ptr<Download>& outDownload)
{
    std::unique_ptr<Download> download(new Download(connection, answer, readbackCount));
    const GfxResult result = codec::EncodingSource::create(side, encoding, layout, readbackCount, download->m_source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outDownload = std::move(download);
    return GFX_RESULT_SUCCESS;
}

void Download::read(const gfx::link::Step& step, const gfx::link::Semaphores& waits)
{
    if (m_reads.size() == m_readbackCount) {
        // Only a client with more reads on their way than there are readbacks gets here
        const GfxResult waited = gfxFenceWait(m_source->fence(m_reads.front().readback), GFX_TIMEOUT_INFINITE);
        finishOldest(waited);
    }
    uint32_t readback = 0;
    const GfxResult result = m_source->read(step, waits, readback);
    if (result != GFX_RESULT_SUCCESS) {
        m_answer.reply(result);
        return;
    }
    m_reads.push_back({ m_answer.defer(), readback });
}

bool Download::pending() const
{
    return !m_reads.empty();
}

GfxFence Download::pendingFence() const
{
    if (m_reads.empty()) {
        return nullptr;
    }
    return m_source->fence(m_reads.front().readback);
}

void Download::poll()
{
    while (!m_reads.empty()) {
        const GfxResult result = gfxFenceWait(m_source->fence(m_reads.front().readback), 0);
        if (result == GFX_RESULT_TIMEOUT) {
            return;
        }
        finishOldest(result);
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
    const PendingRead read = m_reads.front();
    m_reads.pop_front();
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        result = m_source->encode(read.readback, encoded);
    }
    m_connection.sendReply(read.request, result, [&](protocol::Writer& writer) { writer.bytes(encoded.data(), encoded.size()); });
    m_source->release(read.readback);
}

} // namespace gfx::backend::remote::server
