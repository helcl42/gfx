#ifndef GFX_BACKEND_REMOTE_SERVER_WIRE_CONNECTION_H
#define GFX_BACKEND_REMOTE_SERVER_WIRE_CONNECTION_H

#include "../../protocol/Wire.h"
#include "../../transport/ITransport.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::server::wire {

// The server's end: the client's commands come in, the replies, errors and logs go out
class Connection {
public:
    // stream stays its owner's, who greets the client on it and closes it
    explicit Connection(transport::ITransport& stream);

    // Sleeps until a command or the stream's end arrives; false when woken first
    bool waitForCommand();
    // Ends a waitForCommand on another thread at once, or the next one
    void wake();
    // The next command; its arguments stay valid until the next one. False once the stream ends
    bool receive(protocol::Command& command, uint32_t& request, std::span<const uint8_t>& arguments);

    // write adds the outputs, which only a success carries
    template <typename F>
    void sendReply(uint32_t request, GfxResult result, F&& write)
    {
        m_output.clear();
        m_output.value(protocol::MessageHeader{ 0, protocol::MessageKind::Reply });
        m_output.value(protocol::ReplyHeader{ request, result });
        if (result == GFX_RESULT_SUCCESS) {
            write(m_output);
        }
        send(m_output);
    }

    // The failure of a command nobody awaits
    void sendError(protocol::Command command, GfxResult result);
    void sendLog(GfxLogLevel level, const char* message);

private:
    // Fills in the message's size first
    void send(protocol::Writer& message);

    transport::ITransport& m_transport;
    std::vector<uint8_t> m_input;
    protocol::Writer m_output;
    // Apart from m_output: a log may come while a reply is being written
    protocol::Writer m_log;
};

} // namespace gfx::backend::remote::server::wire

#endif // GFX_BACKEND_REMOTE_SERVER_WIRE_CONNECTION_H
