#include "Socket.h"

#include <algorithm>
#include <cerrno>
#include <limits>
#include <type_traits>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

// Needs winsock2.h first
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
    using Native = SOCKET;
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

    void closeHandle(Native socket)
    {
        closesocket(socket);
    }

    // Shutdown waits for a send blocked on another thread, which a peer that stopped reading never ends
    void cancelBlockedCalls(Native socket)
    {
        CancelIoEx(reinterpret_cast<HANDLE>(socket), nullptr);
    }

    // Nothing to do: only processes started to inherit handles get them
    void prepare(Native)
    {
    }

    bool interrupted()
    {
        return false;
    }

    bool connecting()
    {
        return WSAGetLastError() == WSAEWOULDBLOCK;
    }

    void setBlocking(Native socket, bool blocking)
    {
        u_long nonBlocking = blocking ? 0 : 1;
        ioctlsocket(socket, FIONBIO, &nonBlocking);
    }

    // Returns as poll does; connecting uses select, as WSAPoll misses refusals before Windows 10 2004
    int waitFor(Native socket, Readiness readiness, int milliseconds)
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
    using Native = int;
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

    void closeHandle(Native socket)
    {
        ::close(socket);
    }

    // Shutdown wakes them
    void cancelBlockedCalls(Native)
    {
    }

    // Not inherited by child processes; no SIGPIPE on Apple, which lacks MSG_NOSIGNAL
    void prepare(Native socket)
    {
        fcntl(socket, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
        const int enabled = 1;
        setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
    }

    bool interrupted()
    {
        return errno == EINTR;
    }

    bool connecting()
    {
        return errno == EINPROGRESS;
    }

    void setBlocking(Native socket, bool blocking)
    {
        const int flags = fcntl(socket, F_GETFL, 0);
        fcntl(socket, F_SETFL, blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK);
    }

    int waitFor(Native socket, Readiness readiness, int milliseconds)
    {
        pollfd entry{ socket, static_cast<short>(readiness == Readiness::Readable ? POLLIN : POLLOUT), 0 };
        return ::poll(&entry, 1, milliseconds);
    }
#endif

    // At most this much per send or recv call, which take an int on Windows
    constexpr size_t MAX_CHUNK = 1 << 30;

    void setOption(Native socket, int level, int name, int value)
    {
        setsockopt(socket, level, name, reinterpret_cast<const char*>(&value), sizeof(value));
    }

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
    bool readyBy(Native socket, Readiness readiness, Deadline deadline)
    {
        int ready = 0;
        do {
            ready = waitFor(socket, readiness, millisecondsUntil(deadline));
        } while (ready < 0 && interrupted());
        return ready > 0;
    }

    // Non-blocking, so the deadline bounds it
    bool connectBy(Native socket, const addrinfo& address, Deadline deadline)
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

    // The caller frees it; null when host does not resolve
    addrinfo* resolve(const std::string& host, const std::string& port, bool passive)
    {
        if (!startSockets()) {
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

Socket::Socket(Handle handle)
    : m_handle(handle)
{
    static_assert(std::is_same_v<Handle, Native>, "Socket.h's Handle must be the platform's socket type");
    if (valid()) {
        prepare(m_handle);
    }
}

Socket::~Socket()
{
    if (valid()) {
        closeHandle(m_handle);
    }
}

Socket::Socket(Socket&& other) noexcept
    : m_handle(std::exchange(other.m_handle, NO_HANDLE))
{
}

Socket& Socket::operator=(Socket&& other) noexcept
{
    std::swap(m_handle, other.m_handle);
    return *this;
}

Socket Socket::connect(const std::string& host, const std::string& port, Deadline deadline)
{
    addrinfo* found = resolve(host, port, false);
    Socket connected;
    for (const addrinfo* candidate = found; candidate && !connected.valid(); candidate = candidate->ai_next) {
        Socket socket(::socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol));
        if (socket.valid() && connectBy(socket.m_handle, *candidate, deadline)) {
            connected = std::move(socket);
        }
    }
    if (found) {
        freeaddrinfo(found);
    }
    return connected;
}

Socket Socket::listen(const std::string& host, const std::string& port)
{
    addrinfo* found = resolve(host, port, true);
    Socket listening;
    for (const addrinfo* candidate = found; candidate && !listening.valid(); candidate = candidate->ai_next) {
        Socket socket(::socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol));
        if (!socket.valid()) {
            continue;
        }
        setOption(socket.m_handle, SOL_SOCKET, SO_REUSEADDR, 1);
        if (::bind(socket.m_handle, candidate->ai_addr, static_cast<int>(candidate->ai_addrlen)) == 0 && ::listen(socket.m_handle, 8) == 0) {
            listening = std::move(socket);
        }
    }
    if (found) {
        freeaddrinfo(found);
    }
    return listening;
}

bool Socket::valid() const
{
    return m_handle != NO_HANDLE;
}

bool Socket::readable(std::chrono::milliseconds timeout) const
{
    return waitFor(m_handle, Readiness::Readable, static_cast<int>(timeout.count())) > 0;
}

Socket Socket::accept() const
{
    Handle client = NO_HANDLE;
    do {
        client = ::accept(m_handle, nullptr, nullptr);
    } while (client == NO_HANDLE && interrupted());
    return Socket(client);
}

bool Socket::send(const void* data, size_t size)
{
    const auto* bytes = static_cast<const char*>(data);
    while (size > 0) {
        const auto sent = ::send(m_handle, bytes, static_cast<int>(std::min(size, MAX_CHUNK)), SEND_FLAGS);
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

bool Socket::receive(void* data, size_t size, Deadline deadline)
{
    auto* bytes = static_cast<char*>(data);
    while (size > 0) {
        if (deadline != NO_DEADLINE && !readyBy(m_handle, Readiness::Readable, deadline)) {
            return false;
        }
        const auto received = ::recv(m_handle, bytes, static_cast<int>(std::min(size, MAX_CHUNK)), 0);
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

void Socket::shutdown()
{
    cancelBlockedCalls(m_handle);
    ::shutdown(m_handle, SHUTDOWN_BOTH);
}

void Socket::setNoDelay()
{
    setOption(m_handle, IPPROTO_TCP, TCP_NODELAY, 1);
}

void Socket::keepAlive(std::chrono::seconds idle, std::chrono::seconds interval, int probes)
{
    setOption(m_handle, SOL_SOCKET, SO_KEEPALIVE, 1);
#ifdef _WIN32
    // Windows always sends ten probes, so they spread over the same span
    const auto span = std::chrono::duration_cast<std::chrono::milliseconds>(interval * probes);
    tcp_keepalive values{ 1, static_cast<u_long>(std::chrono::milliseconds(idle).count()), static_cast<u_long>(span.count() / 10) };
    DWORD returned = 0;
    WSAIoctl(m_handle, SIO_KEEPALIVE_VALS, &values, static_cast<DWORD>(sizeof(values)), nullptr, 0, &returned, nullptr, nullptr);
#else
#ifdef __APPLE__
    setOption(m_handle, IPPROTO_TCP, TCP_KEEPALIVE, static_cast<int>(idle.count()));
#else
    setOption(m_handle, IPPROTO_TCP, TCP_KEEPIDLE, static_cast<int>(idle.count()));
#endif
    setOption(m_handle, IPPROTO_TCP, TCP_KEEPINTVL, static_cast<int>(interval.count()));
    setOption(m_handle, IPPROTO_TCP, TCP_KEEPCNT, probes);
#endif
}

void Socket::limitRetransmission(std::chrono::seconds timeout)
{
#ifdef _WIN32
    setOption(m_handle, IPPROTO_TCP, TCP_MAXRT, static_cast<int>(timeout.count()));
#elif defined(__APPLE__)
    setOption(m_handle, IPPROTO_TCP, TCP_RXT_CONNDROPTIME, static_cast<int>(timeout.count()));
#else
    setOption(m_handle, IPPROTO_TCP, TCP_USER_TIMEOUT, static_cast<int>(std::chrono::milliseconds(timeout).count()));
#endif
}

} // namespace gfx::backend::remote::transport
