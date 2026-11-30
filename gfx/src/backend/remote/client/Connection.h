#ifndef GFX_BACKEND_REMOTE_CLIENT_CONNECTION_H
#define GFX_BACKEND_REMOTE_CLIENT_CONNECTION_H

#include "backend/remote/codec/FrameCodec.h"
#include "backend/remote/protocol/Wire.h"
#include "backend/remote/transport/Transport.h"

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

namespace gfx::backend::remote::client {

struct Traffic {
    uint64_t sent;
    uint64_t received;
    uint64_t calls;
};

// The client's end: calls without output batch unless synchronous; a call waits for its own reply, which a reader
// thread hands over (in a browser, without threads, the call reads it itself)
class Connection {
public:
    // serverThread serves the other end in this process and is joined once the stream closes; empty for a remote server
    Connection(std::unique_ptr<transport::Transport> stream, GfxBackend serverBackend, codec::FrameEncoding frameEncoding, std::thread serverThread, bool synchronous);
    ~Connection();

    // The backend the server runs the calls on
    GfxBackend serverBackend() const;
    // How the frames of the connection's swapchains travel
    codec::FrameEncoding frameEncoding() const;

    // Unique across connections, so a server finds no object for a handle of another connection
    static uint64_t newId();

    template <typename Write>
    GfxResult post(protocol::Command command, Write&& write)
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
    GfxResult call(protocol::Command command, Write&& write, Read&& read)
    {
        return collect(request(command, std::forward<Write>(write)), std::forward<Read>(read));
    }

    template <typename Write>
    GfxResult call(protocol::Command command, Write&& write)
    {
        return call(command, std::forward<Write>(write), [](protocol::Reader&) {});
    }

    // A call split in two: request sends it without waiting, collect waits for its reply
    template <typename Write>
    uint32_t request(protocol::Command command, Write&& write)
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
        protocol::Reader reader(reply.data(), reply.size());
        const auto header = reader.value<protocol::ReplyHeader>();
        if (header.result == GFX_RESULT_SUCCESS) {
            read(reader);
        }
        return reader.ok() ? header.result : GFX_RESULT_ERROR_DEVICE_LOST;
    }

    // Awaits the reply to request and decodes its bytes
    GfxResult receiveEncoded(uint32_t request, codec::FrameDecoder& decoder, uint8_t* bytes);

    // Whether collect would return without waiting
    bool arrived(uint32_t request);
    // Drops a request whose reply nobody will collect
    void forget(uint32_t request);

    bool synchronous() const;
    void flush();
    Traffic traffic() const;

private:
    size_t begin(protocol::Command command, uint32_t request);
    void end(size_t start);
    void send();
    uint32_t expectReply();
    bool awaitReply(uint32_t request, std::vector<uint8_t>& reply);
    // Takes the next message off the stream; false once it ends
    bool readMessage();
    // The reader thread's loop
    void readReplies();
    // Without a reader thread: reads until the reply arrives, or while messages wait
    void readUntilArrived(uint32_t request, bool wait);
    bool hasArrived(uint32_t request) const;

    static constexpr size_t FLUSH_SIZE = 1 << 20;

    std::unique_ptr<transport::Transport> m_transport;
    const GfxBackend m_serverBackend;
    const codec::FrameEncoding m_frameEncoding;
    std::thread m_server;
    const bool m_synchronous;

    std::mutex m_sendMutex;
    protocol::Writer m_pending;
    uint32_t m_lastRequest{};

    mutable std::mutex m_replyMutex;
    std::condition_variable m_replyArrived;
    // Requests awaiting a reply, holding it once it has arrived
    std::unordered_map<uint32_t, std::optional<std::vector<uint8_t>>> m_replies;
    bool m_lost{};

    std::atomic<uint64_t> m_sent{};
    std::atomic<uint64_t> m_received{};
    std::atomic<uint64_t> m_calls{};

    std::thread m_reader;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_CONNECTION_H
