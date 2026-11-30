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
    uint8_t bytes[protocol::COMMAND_HEADER_SIZE];
    if (!m_transport.receive(bytes, sizeof(bytes))) {
        return false;
    }
    const auto header = protocol::Reader(bytes, sizeof(bytes)).value<protocol::CommandHeader>();
    command = header.command;
    request = header.request;
    m_input.resize(header.size);
    if (header.size > 0 && !m_transport.receive(m_input.data(), header.size)) {
        return false;
    }
    arguments = { m_input.data(), header.size };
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
    m_output.value(protocol::MessageHeader{ 0, protocol::MessageKind::Error });
    m_output.value(protocol::CommandError{ command, result });
    send(m_output);
}

void Connection::sendLog(GfxLogLevel level, const char* message)
{
    m_log.clear();
    m_log.value(protocol::MessageHeader{ 0, protocol::MessageKind::Log });
    m_log.value(protocol::LogHeader{ level });
    m_log.bytes(message, std::strlen(message));
    send(m_log);
}

void Connection::send(protocol::Writer& message)
{
    message.patch(0, static_cast<uint32_t>(message.size() - protocol::MESSAGE_HEADER_SIZE));
    m_transport.send(message.data(), message.size());
}

} // namespace gfx::backend::remote::server
