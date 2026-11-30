#include "Tcp.h"

#include "common/Logger.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace gfx::backend::remote::transport {

namespace {

#ifdef _WIN32
    using Socket = SOCKET;
    constexpr Socket NO_SOCKET = INVALID_SOCKET;
    constexpr int SEND_FLAGS = 0;
    constexpr int SHUTDOWN_BOTH = SD_BOTH;

    bool startSockets()
    {
        static const bool started = [] {
            WSADATA data;
            return WSAStartup(MAKEWORD(2, 2), &data) == 0;
        }();
        return started;
    }

    void closeSocket(Socket socket)
    {
        closesocket(socket);
    }

    bool interrupted()
    {
        return false;
    }

    bool pollReadable(Socket socket, int milliseconds)
    {
        WSAPOLLFD entry{ socket, POLLRDNORM, 0 };
        return WSAPoll(&entry, 1, milliseconds) > 0;
    }
#else
    using Socket = int;
    constexpr Socket NO_SOCKET = -1;
#ifdef MSG_NOSIGNAL
    constexpr int SEND_FLAGS = MSG_NOSIGNAL;
#else
    constexpr int SEND_FLAGS = 0;
#endif
    constexpr int SHUTDOWN_BOTH = SHUT_RDWR;

    bool startSockets()
    {
        return true;
    }

    void closeSocket(Socket socket)
    {
        ::close(socket);
    }

    bool interrupted()
    {
        return errno == EINTR;
    }

    bool pollReadable(Socket socket, int milliseconds)
    {
        pollfd entry{ socket, POLLIN, 0 };
        return ::poll(&entry, 1, milliseconds) > 0;
    }
#endif

    // At most this much per send or recv call, which take an int on Windows
    constexpr size_t MAX_CHUNK = 1 << 30;

    void configure(Socket socket)
    {
        const int enabled = 1;
        // Commands are batched already; waiting to coalesce them only adds latency
        setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&enabled), sizeof(enabled));
#ifdef SO_NOSIGPIPE
        setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
    }

    class TcpTransport : public Transport {
    public:
        explicit TcpTransport(Socket socket)
            : m_socket(socket)
        {
            configure(m_socket);
        }

        ~TcpTransport() override
        {
            close();
            closeSocket(m_socket);
        }

        bool send(const void* data, size_t size) override
        {
            const auto* bytes = static_cast<const char*>(data);
            while (size > 0) {
                const auto sent = ::send(m_socket, bytes, static_cast<int>(std::min(size, MAX_CHUNK)), SEND_FLAGS);
                if (sent <= 0) {
                    if (sent < 0 && interrupted()) {
                        continue;
                    }
                    return false;
                }
                bytes += sent;
                size -= static_cast<size_t>(sent);
            }
            return true;
        }

        bool receive(void* data, size_t size) override
        {
            auto* bytes = static_cast<char*>(data);
            while (size > 0) {
                const auto received = ::recv(m_socket, bytes, static_cast<int>(std::min(size, MAX_CHUNK)), 0);
                if (received <= 0) {
                    if (received < 0 && interrupted()) {
                        continue;
                    }
                    return false;
                }
                bytes += received;
                size -= static_cast<size_t>(received);
            }
            return true;
        }

        bool readable(std::chrono::milliseconds timeout) override
        {
            return pollReadable(m_socket, static_cast<int>(timeout.count()));
        }

        void close() override
        {
            if (!m_closed.exchange(true)) {
                shutdown(m_socket, SHUTDOWN_BOTH);
            }
        }

    private:
        Socket m_socket;
        std::atomic<bool> m_closed{};
    };

    class TcpListener : public Listener {
    public:
        explicit TcpListener(Socket socket)
            : m_socket(socket)
        {
        }

        ~TcpListener() override
        {
            closeSocket(m_socket);
        }

        std::unique_ptr<Transport> accept(std::chrono::milliseconds timeout) override
        {
            if (!pollReadable(m_socket, static_cast<int>(timeout.count()))) {
                return nullptr;
            }
            const Socket client = ::accept(m_socket, nullptr, nullptr);
            if (client != NO_SOCKET) {
                m_failing = false;
                return std::make_unique<TcpTransport>(client);
            }
            if (!interrupted()) {
                // A failure that lasts, such as running out of descriptors, waits out the timeout instead of spinning
                if (!m_failing) {
                    common::Logger::instance().logError("remote server: accepting a client failed");
                }
                m_failing = true;
                std::this_thread::sleep_for(timeout);
            }
            return nullptr;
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

    addrinfo* resolve(const std::string& location, bool passive)
    {
        std::string host;
        std::string port;
        if (!startSockets() || !splitLocation(location, host, port)) {
            return nullptr;
        }
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_flags = passive ? AI_PASSIVE : 0;
        addrinfo* found = nullptr;
        return getaddrinfo(host.c_str(), port.c_str(), &hints, &found) == 0 ? found : nullptr;
    }

} // namespace

std::unique_ptr<Transport> connectTcp(const std::string& location)
{
    addrinfo* found = resolve(location, false);
    Socket connected = NO_SOCKET;
    for (const addrinfo* candidate = found; candidate && connected == NO_SOCKET; candidate = candidate->ai_next) {
        const Socket socket = ::socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol);
        if (socket == NO_SOCKET) {
            continue;
        }
        if (::connect(socket, candidate->ai_addr, static_cast<int>(candidate->ai_addrlen)) == 0) {
            connected = socket;
        } else {
            closeSocket(socket);
        }
    }
    if (found) {
        freeaddrinfo(found);
    }
    return connected == NO_SOCKET ? nullptr : std::make_unique<TcpTransport>(connected);
}

std::unique_ptr<Listener> listenTcp(const std::string& location)
{
    addrinfo* found = resolve(location, true);
    Socket listening = NO_SOCKET;
    for (const addrinfo* candidate = found; candidate && listening == NO_SOCKET; candidate = candidate->ai_next) {
        const Socket socket = ::socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol);
        if (socket == NO_SOCKET) {
            continue;
        }
        const int enabled = 1;
        setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&enabled), sizeof(enabled));
        if (::bind(socket, candidate->ai_addr, static_cast<int>(candidate->ai_addrlen)) == 0 && ::listen(socket, 8) == 0) {
            listening = socket;
        } else {
            closeSocket(socket);
        }
    }
    if (found) {
        freeaddrinfo(found);
    }
    return listening == NO_SOCKET ? nullptr : std::make_unique<TcpListener>(listening);
}

} // namespace gfx::backend::remote::transport
