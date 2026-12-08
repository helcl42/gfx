#include "Tcp.h"

#include "Socket.h"

#include "common/Logger.h"

#include <chrono>
#include <thread>
#include <utility>

namespace gfx::backend::remote::transport::tcp {

namespace {

    class TcpTransport : public ITransport {
    public:
        explicit TcpTransport(Socket socket)
            : m_socket(std::move(socket))
        {
            // Commands are batched already; coalescing only adds latency
            m_socket.setNoDelay();
            // Drops an idle connection ~10 s after its peer vanishes; a busy or paused peer's kernel still answers
            m_socket.keepAlive(std::chrono::seconds(5), std::chrono::seconds(1), 5);
        }

        ~TcpTransport() override
        {
            close();
        }

        bool send(const void* data, size_t size) override
        {
            return m_socket.send(data, size);
        }

        bool receive(void* data, size_t size) override
        {
            return m_socket.receive(data, size, m_deadline);
        }

        bool readable(std::chrono::milliseconds timeout) override
        {
            return m_socket.readable(timeout);
        }

        void wake() override
        {
            m_socket.wake();
        }

        void close() override
        {
            m_socket.shutdown();
        }

        void setDeadline(Deadline deadline) override
        {
            m_deadline = deadline;
        }

        // Connected once created
        bool open() override
        {
            return true;
        }

    private:
        Socket m_socket;
        Deadline m_deadline = NO_DEADLINE;
    };

    class TcpListener : public IListener {
    public:
        explicit TcpListener(Socket socket)
            : m_socket(std::move(socket))
        {
        }

        std::unique_ptr<ITransport> accept(std::chrono::milliseconds timeout) override
        {
            if (!m_socket.readable(timeout)) {
                return nullptr;
            }
            Socket client = m_socket.accept();
            if (client.valid()) {
                m_failing = false;
                return std::make_unique<TcpTransport>(std::move(client));
            }
            // A lasting failure, such as no free descriptors, waits out the timeout instead of spinning
            if (!m_failing) {
                common::Logger::instance().logError("remote server: accepting a client failed");
            }
            m_failing = true;
            std::this_thread::sleep_for(timeout);
            return nullptr;
        }

        void wake() override
        {
            m_socket.wake();
        }

    private:
        Socket m_socket;
        bool m_failing = false;
    };

    // "host:port", or "[host]:port" for an IPv6 host
    bool splitLocation(const std::string& location, std::string& host, std::string& port)
    {
        const size_t colon = location.rfind(':');
        if (colon == std::string::npos || colon + 1 == location.size()) {
            return false;
        }
        host = location.substr(0, colon);
        port = location.substr(colon + 1);
        if (host.size() >= 2 && host.front() == '[' && host.back() == ']') {
            host = host.substr(1, host.size() - 2);
        }
        return !host.empty();
    }

} // namespace

std::unique_ptr<ITransport> connect(const std::string& location, Deadline deadline)
{
    std::string host;
    std::string port;
    if (!splitLocation(location, host, port)) {
        return nullptr;
    }
    Socket socket = Socket::connect(host, port, deadline);
    if (!socket.valid()) {
        return nullptr;
    }
    // Client only: catches unacknowledged data, which keepalive misses; on a server, Linux would also drop clients
    // paused in a debugger
    socket.limitRetransmission(std::chrono::seconds(10));
    auto transport = std::make_unique<TcpTransport>(std::move(socket));
    transport->setDeadline(deadline);
    return transport;
}

std::unique_ptr<IListener> listen(const std::string& location)
{
    std::string host;
    std::string port;
    if (!splitLocation(location, host, port)) {
        return nullptr;
    }
    Socket socket = Socket::listen(host, port);
    return socket.valid() ? std::make_unique<TcpListener>(std::move(socket)) : nullptr;
}

} // namespace gfx::backend::remote::transport::tcp
