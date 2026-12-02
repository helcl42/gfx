#include "Connection.h"

#include "common/Logger.h"

#include <cstddef>
#include <string>

namespace gfx::backend::remote::client {

Connection::Connection(std::unique_ptr<transport::Transport> stream, GfxBackend serverBackend, codec::Encoding frameEncoding, bool synchronous)
    : m_transport(std::move(stream))
    , m_serverBackend(serverBackend)
    , m_frameEncoding(frameEncoding)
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
}

GfxBackend Connection::serverBackend() const
{
    return m_serverBackend;
}

codec::Encoding Connection::frameEncoding() const
{
    return m_frameEncoding;
}

uint64_t Connection::newId()
{
    static std::atomic<uint64_t> next{ 1 };
    return next.fetch_add(1, std::memory_order_relaxed);
}

GfxResult Connection::receiveEncoded(uint32_t request, codec::Decoder& decoder, std::span<const uint8_t>& outBytes)
{
    return collect(request, [&](protocol::Reader& reader) {
        const size_t size = reader.remaining();
        outBytes = decoder.decode({ reader.view(size), size });
        if (outBytes.empty()) {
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
    m_pending.value(protocol::CommandHeader{ 0, command, request });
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

bool Connection::readMessage(Message& outMessage)
{
    uint8_t bytes[protocol::MESSAGE_HEADER_SIZE];
    if (!m_transport->receive(bytes, sizeof(bytes))) {
        return false;
    }
    const auto header = protocol::Reader(bytes, sizeof(bytes)).value<protocol::MessageHeader>();
    m_received += protocol::MESSAGE_HEADER_SIZE + header.size;
    outMessage.kind = header.kind;
    outMessage.payload.resize(header.size);
    return header.size == 0 || m_transport->receive(outMessage.payload.data(), header.size);
}

bool Connection::handleMessage(Message& message)
{
    protocol::Reader reader(message.payload.data(), message.payload.size());
    if (message.kind == protocol::MessageKind::Reply) {
        const auto reply = reader.value<protocol::ReplyHeader>();
        if (!reader.ok()) {
            return false;
        }
        {
            std::scoped_lock lock(m_replyMutex);
            const auto it = m_replies.find(reply.request);
            if (it != m_replies.end()) {
                it->second = std::move(message.payload);
            }
        }
        m_replyArrived.notify_all();
    } else if (message.kind == protocol::MessageKind::Log) {
        const auto log = reader.value<protocol::LogHeader>();
        const size_t length = reader.remaining();
        const std::string text(reinterpret_cast<const char*>(reader.view(length)), length);
        common::Logger::instance().log(log.level, text.c_str());
    } else {
        const auto error = reader.value<protocol::CommandError>();
        common::Logger::instance().logError("remote: command {} failed on the server: {}", static_cast<int>(error.command), gfxResultToString(error.result));
    }
    return true;
}

void Connection::readUntilArrived(uint32_t request, bool wait)
{
    Message message;
    while (!hasArrived(request) && (wait || m_transport->readable(std::chrono::milliseconds(0)))) {
        if (!readMessage(message) || !handleMessage(message)) {
            m_lost = true;
        }
    }
}

void Connection::readReplies()
{
    Message message;
    while (readMessage(message) && handleMessage(message)) {
    }
    {
        std::scoped_lock lock(m_replyMutex);
        m_lost = true;
    }
    m_replyArrived.notify_all();
}

} // namespace gfx::backend::remote::client
