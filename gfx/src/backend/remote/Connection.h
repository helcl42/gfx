#ifndef GFX_BACKEND_REMOTE_CONNECTION_H
#define GFX_BACKEND_REMOTE_CONNECTION_H

#include "Transport.h"
#include "Wire.h"

#include <gfx/gfx.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gfx::backend::remote {

struct Traffic {
    uint64_t sent;
    uint64_t received;
    uint64_t calls;
};

// The client's end: calls without output are batched unless synchronous; a call sends the batch and waits
// for its own reply, which a reader thread hands over, so a waiting thread never holds up the others
class Connection {
public:
    // GFX_REMOTE is the server's address (see openTransport); unset or "loopback" serves in this process on GFX_REMOTE_BACKEND (vulkan, webgpu).
    // GFX_REMOTE_SYNC=1 makes every call wait for the server's result, =0 batches; loopback defaults to 1, TCP to 0
    static std::unique_ptr<Connection> open();
    ~Connection();

    // Unique across connections, so a server finds no object for a handle of another connection
    static uint64_t newId();

    template <typename Write>
    GfxResult post(Command command, Write&& write)
    {
        if (m_synchronous) {
            return call(command, std::forward<Write>(write));
        }
        std::scoped_lock lock(m_sendMutex);
        const size_t start = begin(command, 0);
        write(m_pending);
        end(start);
        if (m_pending.size() >= FLUSH_SIZE) {
            send();
        }
        return GFX_RESULT_SUCCESS;
    }

    template <typename Write, typename Read>
    GfxResult call(Command command, Write&& write, Read&& read)
    {
        return collect(request(command, std::forward<Write>(write)), std::forward<Read>(read));
    }

    template <typename Write>
    GfxResult call(Command command, Write&& write)
    {
        return call(command, std::forward<Write>(write), [](Reader&) {});
    }

    // A call split in two: request sends it without waiting, collect waits for its reply
    template <typename Write>
    uint32_t request(Command command, Write&& write)
    {
        std::scoped_lock lock(m_sendMutex);
        const uint32_t id = expectReply();
        const size_t start = begin(command, id);
        write(m_pending);
        end(start);
        send();
        ++m_calls;
        return id;
    }

    template <typename Read>
    GfxResult collect(uint32_t request, Read&& read)
    {
        std::vector<uint8_t> reply;
        if (!awaitReply(request, reply)) {
            return GFX_RESULT_ERROR_DEVICE_LOST;
        }
        Reader reader(reply.data(), reply.size());
        const auto result = reader.value<GfxResult>();
        if (result == GFX_RESULT_SUCCESS) {
            read(reader);
        }
        return reader.ok() ? result : GFX_RESULT_ERROR_DEVICE_LOST;
    }

    // Whether collect would return without waiting
    bool arrived(uint32_t request);
    // Drops a request whose reply nobody will collect
    void forget(uint32_t request);

    bool synchronous() const;
    void flush();
    Traffic traffic() const;

private:
    Connection(std::unique_ptr<Transport> transport, std::thread server, bool synchronous);

    size_t begin(Command command, uint32_t request);
    void end(size_t start);
    void send();
    uint32_t expectReply();
    bool awaitReply(uint32_t request, std::vector<uint8_t>& reply);
    void readReplies();

    static constexpr size_t FLUSH_SIZE = 1 << 20;

    std::unique_ptr<Transport> m_transport;
    std::thread m_server;
    const bool m_synchronous;

    std::mutex m_sendMutex;
    Writer m_pending;
    uint32_t m_lastRequest{};

    std::mutex m_replyMutex;
    std::condition_variable m_replyArrived;
    // Requests awaiting a reply, holding it once it has arrived
    std::unordered_map<uint32_t, std::optional<std::vector<uint8_t>>> m_replies;
    bool m_lost{};

    std::atomic<uint64_t> m_sent{};
    std::atomic<uint64_t> m_received{};
    std::atomic<uint64_t> m_calls{};

    std::thread m_reader;
};

} // namespace gfx::backend::remote

#endif // GFX_BACKEND_REMOTE_CONNECTION_H
