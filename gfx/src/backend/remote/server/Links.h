#ifndef GFX_BACKEND_REMOTE_SERVER_LINKS_H
#define GFX_BACKEND_REMOTE_SERVER_LINKS_H

#include "Answer.h"
#include "Connection.h"
#include "ObjectTable.h"

#include "link/Destination.h"
#include "link/Link.h"
#include "link/Plan.h"
#include "link/Source.h"

#include "../codec/Codec.h"
#include "../protocol/Serialization.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

namespace gfx::backend::remote::server {

// The server's sides of device links: a download reads and sends encoded bytes, an upload decodes and writes them
class Links {
public:
    Links(ObjectTable& objects, Connection& connection, Answer& answer);

    void create(uint64_t deviceId, uint64_t id, bool download, GfxQueue queue, codec::Encoding encoding, codec::Layout layout, uint32_t count, gfx::link::Step step);
    void destroy(uint64_t id);
    void download(uint64_t id, gfx::link::Semaphores waits);
    GfxResult upload(uint64_t id, gfx::link::Semaphores waits, gfx::link::Semaphores signals, GfxFence fence, protocol::Bytes encoded);

    bool pending() const;
    // Replies to the downloads whose reads finished
    void poll();
    // Null when no read is pending
    GfxFence pendingReadFence() const;

private:
    // A download's read, replied to once its fence signals
    struct PendingRead {
        uint32_t request;
        uint32_t readback;
    };

    struct LinkSide {
        std::unique_ptr<gfx::link::Source> source;
        std::unique_ptr<codec::Encoder> encoder;
        uint32_t readbackCount;
        // Oldest first
        std::deque<PendingRead> reads;

        std::unique_ptr<gfx::link::Destination> destination;
        std::unique_ptr<codec::Decoder> decoder;
        // Last decoded bytes, the delta's base
        std::vector<uint8_t> bytes;
    };

    void release(uint64_t id);
    // Replies to the link's oldest read
    void finishRead(LinkSide& link, GfxResult result);

    ObjectTable& m_objects;
    Connection& m_connection;
    Answer& m_answer;
    std::unordered_map<uint64_t, LinkSide> m_links;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_LINKS_H
