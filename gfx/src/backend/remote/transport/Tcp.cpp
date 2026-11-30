#include "Tcp.h"

#include "common/Logger.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <limits>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

// After winsock2.h, which it builds on
#include <mstcpip.h>
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace gfx::backend::remote::transport {

namespace {

    enum class Readiness {
        Readable,
        Connected,
    };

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

    bool connecting()
    {
        return WSAGetLastError() == WSAEWOULDBLOCK;
    }

    void setBlocking(Socket socket, bool blocking)
    {
        u_long nonBlocking = blocking ? 0 : 1;
        ioctlsocket(socket, FIONBIO, &nonBlocking);
    }

    // Returns as poll does. Connecting selects, as WSAPoll misses a refused connection before Windows 10 2004
    int waitFor(Socket socket, Readiness readiness, int milliseconds)
    {
        if (readiness == Readiness::Readable) {
            WSAPOLLFD entry{ socket, POLLRDNORM, 0 };
            return WSAPoll(&entry, 1, milliseconds);
        }
        fd_set connected;
        FD_ZERO(&connected);
        FD_SET(socket, &connected);
        fd_set failed = connected;
        timeval timeout{ milliseconds / 1000, milliseconds % 1000 * 1000 };
        return select(0, nullptr, &connected, &failed, milliseconds < 0 ? nullptr : &timeout);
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

    bool connecting()
    {
        return errno == EINPROGRESS;
    }

    void setBlocking(Socket socket, bool blocking)
    {
        const int flags = fcntl(socket, F_GETFL, 0);
        fcntl(socket, F_SETFL, blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK);
    }

    int waitFor(Socket socket, Readiness readiness, int milliseconds)
    {
        pollfd entry{ socket, static_cast<short>(readiness == Readiness::Readable ? POLLIN : POLLOUT), 0 };
        return ::poll(&entry, 1, milliseconds);
    }
#endif

    // At most this much per send or recv call, which take an int on Windows
    constexpr size_t MAX_CHUNK = 1 << 30;

    // For poll: rounded up, -1 for no deadline
    int millisecondsUntil(Deadline deadline)
    {
        if (deadline == NO_DEADLINE) {
            return -1;
        }
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        return static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(left, 0, std::numeric_limits<int>::max()));
    }

    // Retries interrupted waits; false once the deadline passes
    bool readyBy(Socket socket, Readiness readiness, Deadline deadline)
    {
        int ready = 0;
        do {
            ready = waitFor(socket, readiness, millisecondsUntil(deadline));
        } while (ready < 0 && interrupted());
        return ready > 0;
    }

    bool pollReadable(Socket socket, int milliseconds)
    {
        return waitFor(socket, Readiness::Readable, milliseconds) > 0;
    }

    // Ends an idle connection about 10 s after its peer vanished; a busy or paused peer's kernel still answers
    void keepAlive(Socket socket)
    {
        const int enabled = 1;
        setsockopt(socket, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&enabled), sizeof(enabled));
#ifdef _WIN32
        // Windows sends ten probes
        tcp_keepalive probing{ 1, 5000, 500 };
        DWORD returned = 0;
        WSAIoctl(socket, SIO_KEEPALIVE_VALS, &probing, static_cast<DWORD>(sizeof(probing)), nullptr, 0, &returned, nullptr, nullptr);
#else
        const int idleSeconds = 5;
        const int intervalSeconds = 1;
        const int probes = 5;
#ifdef __APPLE__
        setsockopt(socket, IPPROTO_TCP, TCP_KEEPALIVE, &idleSeconds, sizeof(idleSeconds));
#else
        setsockopt(socket, IPPROTO_TCP, TCP_KEEPIDLE, &idleSeconds, sizeof(idleSeconds));
#endif
        setsockopt(socket, IPPROTO_TCP, TCP_KEEPINTVL, &intervalSeconds, sizeof(intervalSeconds));
        setsockopt(socket, IPPROTO_TCP, TCP_KEEPCNT, &probes, sizeof(probes));
#endif
    }

    // Client only: ends the connection once sent data goes 10 s unacknowledged, which keepalive misses. Linux also
    // counts a peer that stops reading, so a server would drop clients paused in a debugger
    void limitRetransmission(Socket socket)
    {
#ifdef _WIN32
        const DWORD seconds = 10;
        setsockopt(socket, IPPROTO_TCP, TCP_MAXRT, reinterpret_cast<const char*>(&seconds), sizeof(seconds));
#elif defined(__APPLE__)
        const int seconds = 10;
        setsockopt(socket, IPPROTO_TCP, TCP_RXT_CONNDROPTIME, &seconds, sizeof(seconds));
#else
        const unsigned int milliseconds = 10000;
        setsockopt(socket, IPPROTO_TCP, TCP_USER_TIMEOUT, &milliseconds, sizeof(milliseconds));
#endif
    }

    void configure(Socket socket)
    {
        const int enabled = 1;
        // Commands are batched already; waiting to coalesce them only adds latency
        setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&enabled), sizeof(enabled));
#ifdef SO_NOSIGPIPE
        setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
        keepAlive(socket);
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
                if (m_deadline != NO_DEADLINE && !readyBy(m_socket, Readiness::Readable, m_deadline)) {
                    return false;
                }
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

        void setDeadline(Deadline deadline) override
        {
            m_deadline = deadline;
        }

    private:
        Socket m_socket;
        Deadline m_deadline = NO_DEADLINE;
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

    // Without blocking, so the deadline can end the wait
    bool connectBy(Socket socket, const addrinfo& address, Deadline deadline)
    {
        setBlocking(socket, false);
        bool connected = ::connect(socket, address.ai_addr, static_cast<int>(address.ai_addrlen)) == 0;
        if (!connected && connecting() && readyBy(socket, Readiness::Connected, deadline)) {
            int error = 0;
            auto size = static_cast<socklen_t>(sizeof(error));
            connected = getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) == 0 && error == 0;
        }
        setBlocking(socket, true);
        return connected;
    }

} // namespace

std::unique_ptr<Transport> connectTcp(const std::string& location, Deadline deadline)
{
    addrinfo* found = resolve(location, false);
    Socket connected = NO_SOCKET;
    for (const addrinfo* candidate = found; candidate && connected == NO_SOCKET; candidate = candidate->ai_next) {
        const Socket socket = ::socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol);
        if (socket == NO_SOCKET) {
            continue;
        }
        if (connectBy(socket, *candidate, deadline)) {
            connected = socket;
        } else {
            closeSocket(socket);
        }
    }
    if (found) {
        freeaddrinfo(found);
    }
    if (connected == NO_SOCKET) {
        return nullptr;
    }
    limitRetransmission(connected);
    auto transport = std::make_unique<TcpTransport>(connected);
    transport->setDeadline(deadline);
    return transport;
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
