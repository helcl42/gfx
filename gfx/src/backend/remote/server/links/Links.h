#ifndef GFX_BACKEND_REMOTE_SERVER_LINKS_LINKS_H
#define GFX_BACKEND_REMOTE_SERVER_LINKS_LINKS_H

#include "../objects/ObjectTable.h"
#include "../waits/Watcher.h"
#include "../wire/Answer.h"
#include "../wire/Connection.h"
#include "Download.h"

#include "link/Link.h"
#include "link/Plan.h"

#include "../../codec/DecodingDestination.h"
#include "../../protocol/Serialization.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace gfx::backend::remote::server::links {

// The server's sides of device links: a download reads and sends encoded bytes, an upload decodes and writes them
class Links {
public:
    Links(objects::ObjectTable& objects, wire::Connection& connection, wire::Answer& answer, waits::Watcher& watcher);

    void createDownload(uint64_t deviceId, uint64_t id, GfxQueue queue, codec::Encoding encoding, codec::Layout layout, uint32_t count);
    void createUpload(uint64_t deviceId, uint64_t id, GfxQueue queue, codec::Encoding encoding, codec::Layout layout, uint32_t count);
    void destroy(uint64_t id);
    void download(uint64_t id, gfx::link::Region region, gfx::link::Semaphores waits);
    GfxResult upload(uint64_t id, gfx::link::Region region, gfx::link::Semaphores waits, gfx::link::Semaphores signals, GfxFence fence, protocol::Bytes encoded);

    // Replies to the downloads whose reads finished
    void poll();

private:
    void releaseDownload(uint64_t id);
    void releaseUpload(uint64_t id);

    objects::ObjectTable& m_objects;
    wire::Connection& m_connection;
    wire::Answer& m_answer;
    waits::Watcher& m_watcher;
    std::unordered_map<uint64_t, std::unique_ptr<Download>> m_downloads;
    std::unordered_map<uint64_t, std::unique_ptr<codec::DecodingDestination>> m_uploads;
};

} // namespace gfx::backend::remote::server::links

#endif // GFX_BACKEND_REMOTE_SERVER_LINKS_LINKS_H
