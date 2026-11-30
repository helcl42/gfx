#ifndef GFX_BACKEND_REMOTE_SERVER_CONNECTION_H
#define GFX_BACKEND_REMOTE_SERVER_CONNECTION_H

#include "backend/remote/codec/FrameCodec.h"
#include "backend/remote/protocol/Wire.h"
#include "backend/remote/transport/Transport.h"

#include <gfx/gfx.h>

#include <chrono>
#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::server {

// The server's end: the client's commands come in, the replies, errors and logs go out
class Connection {
public:
    // stream stays its owner's, who greets the client on it and closes it
    explicit Connection(transport::Transport& stream);

    // Whether a command arrives within timeout
    bool readable(std::chrono::milliseconds timeout);
    // The next command; its arguments stay valid until the next one. False once the stream ends
    bool receive(protocol::Command& command, uint32_t& request, std::span<const uint8_t>& arguments);

    // write adds the outputs, which only a success carries
    template <typename F>
    void sendReply(uint32_t request, GfxResult result, F&& write)
    {
        m_output.clear();
        m_output.value(uint32_t{});
        m_output.value(protocol::MessageKind::Reply);
        m_output.value(request);
        m_output.value(result);
        if (result == GFX_RESULT_SUCCESS) {
            write(m_output);
        }
        send(m_output);
    }

    // Replies to request with the bytes encoded, which stay readable until it returns: an encoding may send them as they are
    void sendEncoded(uint32_t request, GfxResult result, codec::FrameEncoder& encoder, const uint8_t* bytes);
    // The failure of a command nobody awaits
    void sendError(protocol::Command command, GfxResult result);
    void sendLog(GfxLogLevel level, const char* message);

private:
    // Fills in the message's size first
    void send(protocol::Writer& message);

    transport::Transport& m_transport;
    std::vector<uint8_t> m_input;
    protocol::Writer m_output;
    // Apart from m_output: a log may come while a reply is being written
    protocol::Writer m_log;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_CONNECTION_H
