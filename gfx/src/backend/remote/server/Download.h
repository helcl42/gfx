#ifndef GFX_BACKEND_REMOTE_SERVER_DOWNLOAD_H
#define GFX_BACKEND_REMOTE_SERVER_DOWNLOAD_H

#include "Answer.h"
#include "Connection.h"
#include "Watcher.h"

#include "link/Link.h"
#include "link/Plan.h"

#include "../codec/Codec.h"
#include "../codec/EncodingSource.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <deque>
#include <memory>

namespace gfx::backend::remote::server {

// GPU reads answered with their encoded bytes, oldest first: a download link's transfers, a swapchain's presents
class Download {
public:
    static GfxResult create(Connection& connection, Answer& answer, Watcher& watcher, const gfx::link::Side& side, codec::Encoding encoding, const codec::Layout& layout, uint32_t readbackCount, std::unique_ptr<Download>& outDownload);

    // Answers the command once the read finishes; with every readback on its way, first answers the oldest read
    void read(const gfx::link::ReadStep& step, const gfx::link::Semaphores& waits);
    // Answers the reads that finished
    void poll();
    // Answers each read still on its way with result, before the download goes
    void cancel(GfxResult result);

private:
    struct PendingRead {
        uint32_t request;
        uint32_t readback;
        // Of the readback's fence
        std::unique_ptr<Watch> watch;
    };

    Download(Connection& connection, Answer& answer, Watcher& watcher, uint32_t readbackCount);

    // Answers the oldest read, whose fence wait ended with result
    void finishOldest(GfxResult result);

    Connection& m_connection;
    Answer& m_answer;
    Watcher& m_watcher;
    const uint32_t m_readbackCount;
    std::unique_ptr<codec::EncodingSource> m_source;
    std::deque<PendingRead> m_reads;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_DOWNLOAD_H
