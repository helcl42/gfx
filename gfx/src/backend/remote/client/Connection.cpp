#include "Connection.h"

#include "common/Logger.h"

#include <cstddef>
#include <cstring>
#include <string>

namespace gfx::backend::remote::client {

Connection::Connection(std::unique_ptr<transport::Transport> stream, GfxBackend serverBackend, codec::FrameEncoding frameEncoding, std::thread serverThread, bool synchronous)
    : m_transport(std::move(stream))
    , m_serverBackend(serverBackend)
    , m_frameEncoding(frameEncoding)
    , m_server(std::move(serverThread))
    , m_synchronous(synchronous)
{
#ifndef GFX_HAS_EMSCRIPTEN
    m_reader = std::thread([this] { readReplies(); });
#endif
}

Connection::~Connection()
{
    flush();
    m_transport->close();
    if (m_reader.joinable()) {
        m_reader.join();
    }
    if (m_server.joinable()) {
        m_server.join();
    }
}

GfxBackend Connection::serverBackend() const
{
    return m_serverBackend;
}

codec::FrameEncoding Connection::frameEncoding() const
{
    return m_frameEncoding;
}

uint64_t Connection::newId()
{
    static std::atomic<uint64_t> next{ 1 };
    return next.fetch_add(1, std::memory_order_relaxed);
}

GfxResult Connection::receiveEncoded(uint32_t request, codec::FrameDecoder& decoder, uint8_t* bytes)
{
    return collect(request, [&](protocol::Reader& reader) {
        const size_t size = reader.remaining();
        if (!decoder.decode(reader.view(size), size, bytes)) {
            reader.fail();
        }
    });
}

bool Connection::arrived(uint32_t request)
{
#ifdef GFX_HAS_EMSCRIPTEN
    readUntilArrived(request, false);
#endif
    return hasArrived(request);
}

bool Connection::hasArrived(uint32_t request) const
{
    std::scoped_lock lock(m_replyMutex);
    return m_lost || m_replies.at(request).has_value();
}

void Connection::forget(uint32_t request)
{
    std::scoped_lock lock(m_replyMutex);
    m_replies.erase(request);
}

bool Connection::synchronous() const
{
    return m_synchronous;
}

void Connection::flush()
{
    std::scoped_lock lock(m_sendMutex);
    send();
}

Traffic Connection::traffic() const
{
    return { m_sent.load(), m_received.load(), m_calls.load() };
}

size_t Connection::begin(protocol::Command command, uint32_t request)
{
    const size_t start = m_pending.size();
    m_pending.value(uint32_t{});
    m_pending.value(command);
    m_pending.value(request);
    return start;
}

void Connection::end(size_t start)
{
    m_pending.patch(start, static_cast<uint32_t>(m_pending.size() - start - protocol::COMMAND_HEADER_SIZE));
}

// A failed send ends the connection, which wakes every waiting call
void Connection::send()
{
    if (m_pending.size() == 0) {
        return;
    }
    if (!m_transport->send(m_pending.data(), m_pending.size())) {
        m_transport->close();
    }
    m_sent += m_pending.size();
    m_pending.clear();
}

uint32_t Connection::expectReply()
{
    do {
        ++m_lastRequest;
    } while (m_lastRequest == 0);
    std::scoped_lock lock(m_replyMutex);
    m_replies[m_lastRequest];
    return m_lastRequest;
}

bool Connection::awaitReply(uint32_t request, std::vector<uint8_t>& reply)
{
#ifdef GFX_HAS_EMSCRIPTEN
    readUntilArrived(request, true);
#endif
    std::unique_lock lock(m_replyMutex);
    m_replyArrived.wait(lock, [&] { return m_lost || m_replies.at(request).has_value(); });
    auto awaited = m_replies.extract(request);
    if (!awaited.mapped()) {
        return false;
    }
    reply = std::move(*awaited.mapped());
    return true;
}

bool Connection::readMessage()
{
    uint8_t header[protocol::MESSAGE_HEADER_SIZE];
    if (!m_transport->receive(header, sizeof(header))) {
        return false;
    }
    uint32_t size = 0;
    protocol::MessageKind kind{};
    std::memcpy(&size, header, sizeof(size));
    std::memcpy(&kind, header + sizeof(size), sizeof(kind));
    m_received += protocol::MESSAGE_HEADER_SIZE + size;
    uint32_t request = 0;
    if (kind == protocol::MessageKind::Reply) {
        if (size < sizeof(request) || !m_transport->receive(&request, sizeof(request))) {
            return false;
        }
        size -= sizeof(request);
    }
    std::vector<uint8_t> payload(size);
    if (size > 0 && !m_transport->receive(payload.data(), size)) {
        return false;
    }

    if (kind == protocol::MessageKind::Reply) {
        {
            std::scoped_lock lock(m_replyMutex);
            const auto it = m_replies.find(request);
            if (it != m_replies.end()) {
                it->second = std::move(payload);
            }
        }
        m_replyArrived.notify_all();
    } else if (kind == protocol::MessageKind::Log) {
        protocol::Reader reader(payload.data(), payload.size());
        const auto level = reader.value<GfxLogLevel>();
        const size_t length = reader.remaining();
        const std::string message(reinterpret_cast<const char*>(reader.view(length)), length);
        common::Logger::instance().log(level, message.c_str());
    } else {
        protocol::Reader reader(payload.data(), payload.size());
        const auto command = reader.value<protocol::Command>();
        const auto result = reader.value<GfxResult>();
        common::Logger::instance().logError("remote: command {} failed on the server: {}", static_cast<int>(command), gfxResultToString(result));
    }
    return true;
}

void Connection::readUntilArrived(uint32_t request, bool wait)
{
    while (!hasArrived(request) && (wait || m_transport->readable(std::chrono::milliseconds(0)))) {
        if (!readMessage()) {
            m_lost = true;
        }
    }
}

void Connection::readReplies()
{
    while (readMessage()) {
    }
    {
        std::scoped_lock lock(m_replyMutex);
        m_lost = true;
    }
    m_replyArrived.notify_all();
}

} // namespace gfx::backend::remote::client
