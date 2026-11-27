#include "Connection.h"

#include "Handshake.h"
#include "Server.h"

#include "common/Logger.h"

#include <cstdlib>
#include <cstring>

namespace gfx::backend::remote {

namespace {

    GfxBackend serverBackend()
    {
        const char* name = std::getenv("GFX_REMOTE_BACKEND");
        return name && std::strcmp(name, "webgpu") == 0 ? GFX_BACKEND_WEBGPU : GFX_BACKEND_VULKAN;
    }

    bool greeted(Transport& transport, const char* server)
    {
        switch (greetServer(transport)) {
        case Greeting::Accepted:
            return true;
        case Greeting::Refused:
            common::Logger::instance().logError("remote: {} runs another protocol version or struct layout", server);
            return false;
        case Greeting::Lost:
            break;
        }
        common::Logger::instance().logError("remote: {} closed the connection before the handshake", server);
        return false;
    }

    bool isSynchronous(bool loopback)
    {
        const char* value = std::getenv("GFX_REMOTE_SYNC");
        return value ? std::strcmp(value, "0") != 0 : loopback;
    }

} // namespace

std::unique_ptr<Connection> Connection::open()
{
    const char* address = std::getenv("GFX_REMOTE");
    if (address && std::strcmp(address, "loopback") != 0) {
        auto transport = openTransport(address);
        if (!transport) {
            common::Logger::instance().logError("remote: cannot connect to {}", address);
            return nullptr;
        }
        if (!greeted(*transport, address)) {
            return nullptr;
        }
        common::Logger::instance().logInfo("remote: connected to {}", address);
        return std::unique_ptr<Connection>(new Connection(std::move(transport), std::thread(), isSynchronous(false)));
    }

    auto [client, server] = createLoopback();
    std::thread thread([transport = std::move(server), backend = serverBackend()]() mutable {
        Server(std::move(transport), backend).run();
    });
    if (!greeted(*client, "the loopback server")) {
        client->close();
        thread.join();
        return nullptr;
    }
    return std::unique_ptr<Connection>(new Connection(std::move(client), std::move(thread), isSynchronous(true)));
}

Connection::Connection(std::unique_ptr<Transport> transport, std::thread server, bool synchronous)
    : m_transport(std::move(transport))
    , m_server(std::move(server))
    , m_synchronous(synchronous)
    , m_reader([this] { readReplies(); })
{
}

Connection::~Connection()
{
    flush();
    m_transport->close();
    m_reader.join();
    if (m_server.joinable()) {
        m_server.join();
    }
}

uint64_t Connection::newId()
{
    static std::atomic<uint64_t> next{ 1 };
    return next.fetch_add(1, std::memory_order_relaxed);
}

bool Connection::arrived(uint32_t request)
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

size_t Connection::begin(Command command, uint32_t request)
{
    const size_t start = m_pending.size();
    m_pending.value(uint32_t{});
    m_pending.value(command);
    m_pending.value(request);
    return start;
}

void Connection::end(size_t start)
{
    m_pending.patch(start, static_cast<uint32_t>(m_pending.size() - start - COMMAND_HEADER_SIZE));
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
    std::unique_lock lock(m_replyMutex);
    m_replyArrived.wait(lock, [&] { return m_lost || m_replies.at(request).has_value(); });
    auto awaited = m_replies.extract(request);
    if (!awaited.mapped()) {
        return false;
    }
    reply = std::move(*awaited.mapped());
    return true;
}

void Connection::readReplies()
{
    for (;;) {
        uint8_t header[MESSAGE_HEADER_SIZE];
        if (!m_transport->receive(header, sizeof(header))) {
            break;
        }
        uint32_t size = 0;
        MessageKind kind{};
        std::memcpy(&size, header, sizeof(size));
        std::memcpy(&kind, header + sizeof(size), sizeof(kind));
        m_received += MESSAGE_HEADER_SIZE + size;
        uint32_t request = 0;
        if (kind == MessageKind::Reply) {
            if (size < sizeof(request) || !m_transport->receive(&request, sizeof(request))) {
                break;
            }
            size -= sizeof(request);
        }
        std::vector<uint8_t> payload(size);
        if (size > 0 && !m_transport->receive(payload.data(), size)) {
            break;
        }

        if (kind == MessageKind::Reply) {
            {
                std::scoped_lock lock(m_replyMutex);
                const auto it = m_replies.find(request);
                if (it != m_replies.end()) {
                    it->second = std::move(payload);
                }
            }
            m_replyArrived.notify_all();
        } else {
            Reader reader(payload.data(), payload.size());
            const auto command = reader.value<Command>();
            const auto result = reader.value<GfxResult>();
            common::Logger::instance().logError("remote: command {} failed on the server: {}", static_cast<int>(command), gfxResultToString(result));
        }
    }
    {
        std::scoped_lock lock(m_replyMutex);
        m_lost = true;
    }
    m_replyArrived.notify_all();
}

} // namespace gfx::backend::remote
