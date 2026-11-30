#include "Connection.h"

#include <cstring>

namespace gfx::backend::remote::server {

Connection::Connection(transport::Transport& stream)
    : m_transport(stream)
{
}

bool Connection::readable(std::chrono::milliseconds timeout)
{
    return m_transport.readable(timeout);
}

bool Connection::receive(protocol::Command& command, uint32_t& request, std::span<const uint8_t>& arguments)
{
    uint8_t header[protocol::COMMAND_HEADER_SIZE];
    if (!m_transport.receive(header, sizeof(header))) {
        return false;
    }
    uint32_t size = 0;
    std::memcpy(&size, header, sizeof(size));
    std::memcpy(&command, header + sizeof(size), sizeof(command));
    std::memcpy(&request, header + sizeof(size) + sizeof(command), sizeof(request));
    m_input.resize(size);
    if (size > 0 && !m_transport.receive(m_input.data(), size)) {
        return false;
    }
    arguments = { m_input.data(), size };
    return true;
}

void Connection::sendEncoded(uint32_t request, GfxResult result, codec::FrameEncoder& encoder, const uint8_t* bytes)
{
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        encoded = encoder.encode(bytes);
        result = encoded.empty() ? GFX_RESULT_ERROR_UNKNOWN : GFX_RESULT_SUCCESS;
    }
    sendReply(request, result, [&](protocol::Writer& writer) { writer.bytes(encoded.data(), encoded.size()); });
}

void Connection::sendError(protocol::Command command, GfxResult result)
{
    m_output.clear();
    m_output.value(uint32_t{});
    m_output.value(protocol::MessageKind::Error);
    m_output.value(command);
    m_output.value(result);
    send(m_output);
}

void Connection::sendLog(GfxLogLevel level, const char* message)
{
    m_log.clear();
    m_log.value(uint32_t{});
    m_log.value(protocol::MessageKind::Log);
    m_log.value(level);
    m_log.bytes(message, std::strlen(message));
    send(m_log);
}

void Connection::send(protocol::Writer& message)
{
    message.patch(0, static_cast<uint32_t>(message.size() - protocol::MESSAGE_HEADER_SIZE));
    m_transport.send(message.data(), message.size());
}

} // namespace gfx::backend::remote::server
