#include "Socket.h"

#include <algorithm>
#include <cerrno>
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

namespace gfx::backend::remote::transport::tcp {

namespace {

    enum class Readiness {
        Readable,
        Writable,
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

    bool wouldBlock()
    {
        return WSAGetLastError() == WSAEWOULDBLOCK;
    }

    void setNonBlocking(Native socket)
    {
        u_long nonBlocking = 1;
        ioctlsocket(socket, FIONBIO, &nonBlocking);
    }

    constexpr Native NO_SOCKET = INVALID_SOCKET;
    // Nothing documented ends a WSAPoll from another thread, so waits also watch a wake
    constexpr bool SHUTDOWN_NEEDS_WAKE = true;

    using PollEntry = WSAPOLLFD;
    constexpr short POLL_READABLE = POLLRDNORM;

    int pollEntries(PollEntry* entries, size_t count, int milliseconds)
    {
        return WSAPoll(entries, static_cast<ULONG>(count), milliseconds);
    }

    // Returns as poll does; connecting uses select, as WSAPoll misses refusals before Windows 10 2004
    int waitFor(Native socket, Native wake, Readiness readiness, int milliseconds)
    {
        if (readiness != Readiness::Connected) {
            WSAPOLLFD entries[] = {
                { socket, static_cast<SHORT>(readiness == Readiness::Readable ? POLLRDNORM : POLLWRNORM), 0 },
                { wake, POLLRDNORM, 0 },
            };
            return WSAPoll(entries, wake == INVALID_SOCKET ? 1 : 2, milliseconds);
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

    bool wouldBlock()
    {
        return errno == EAGAIN || errno == EWOULDBLOCK;
    }

    void setNonBlocking(Native socket)
    {
        fcntl(socket, F_SETFL, fcntl(socket, F_GETFL, 0) | O_NONBLOCK);
    }

    constexpr Native NO_SOCKET = -1;
    // Shutdown ends a poll on another thread
    constexpr bool SHUTDOWN_NEEDS_WAKE = false;

    using PollEntry = pollfd;
    constexpr short POLL_READABLE = POLLIN;

    int pollEntries(PollEntry* entries, size_t count, int milliseconds)
    {
        return ::poll(entries, static_cast<nfds_t>(count), milliseconds);
    }

    int waitFor(Native socket, Native, Readiness readiness, int milliseconds)
    {
        pollfd entry{ socket, static_cast<short>(readiness == Readiness::Readable ? POLLIN : POLLOUT), 0 };
        return ::poll(&entry, 1, milliseconds);
    }
#endif

    // A loopback UDP socket connected to itself, so only its own bytes reach it; one wakes a poll on another thread
    bool openWake(Native& outWake)
    {
        outWake = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (outWake == NO_SOCKET) {
            return false;
        }
        prepare(outWake);
        setNonBlocking(outWake);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        auto* name = reinterpret_cast<sockaddr*>(&address);
        socklen_t size = sizeof(address);
        if (::bind(outWake, name, size) != 0) {
            return false;
        }
        if (getsockname(outWake, name, &size) != 0) {
            return false;
        }
        return ::connect(outWake, name, size) == 0;
    }

    void signalWake(Native wake)
    {
        if (wake == NO_SOCKET) {
            return;
        }
        const char byte = 0;
        ::send(wake, &byte, 1, SEND_FLAGS);
    }

    // Takes the waking datagrams, so the next poll waits again
    void drainWake(Native wake)
    {
        char byte = 0;
        while (::recv(wake, &byte, 1, 0) > 0) {
        }
    }

    // At most this much per send or recv call, which take an int on Windows
    constexpr size_t MAX_CHUNK = 1 << 30;

    void setOption(Native socket, int level, int name, int value)
    {
        setsockopt(socket, level, name, reinterpret_cast<const char*>(&value), sizeof(value));
    }

    // Retries interrupted waits; false once the deadline passes
    bool readyBy(Native socket, Native wake, Readiness readiness, Deadline deadline)
    {
        int ready = 0;
        do {
            ready = waitFor(socket, wake, readiness, millisecondsUntil(deadline));
        } while (ready < 0 && interrupted());
        return ready > 0;
    }

    // Right after a failed send or recv, as it reads that call's error
    bool readyToRetry(Native socket, Native wake, Readiness readiness, Deadline deadline)
    {
        return interrupted() || (wouldBlock() && readyBy(socket, wake, readiness, deadline));
    }

    // Non-blocking, so the deadline bounds it
    bool connectBy(Native socket, Native wake, const addrinfo& address, Deadline deadline)
    {
        bool connected = ::connect(socket, address.ai_addr, static_cast<int>(address.ai_addrlen)) == 0;
        if (!connected && connecting() && readyBy(socket, wake, Readiness::Connected, deadline)) {
            int error = 0;
            auto size = static_cast<socklen_t>(sizeof(error));
            connected = getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) == 0 && error == 0;
        }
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
    if (m_shutdownWake != NO_HANDLE) {
        closeHandle(m_shutdownWake);
    }
    if (m_wake != NO_HANDLE) {
        closeHandle(m_wake);
    }
}

Socket::Socket(Socket&& other) noexcept
    : m_handle(std::exchange(other.m_handle, NO_HANDLE))
    , m_shutdownWake(std::exchange(other.m_shutdownWake, NO_HANDLE))
    , m_wake(std::exchange(other.m_wake, NO_HANDLE))
{
}

Socket& Socket::operator=(Socket&& other) noexcept
{
    std::swap(m_handle, other.m_handle);
    std::swap(m_shutdownWake, other.m_shutdownWake);
    std::swap(m_wake, other.m_wake);
    return *this;
}

Socket Socket::connect(const std::string& host, const std::string& port, Deadline deadline)
{
    addrinfo* found = resolve(host, port, false);
    Socket connected;
    for (const addrinfo* candidate = found; candidate && !connected.valid(); candidate = candidate->ai_next) {
        Socket socket(::socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol));
        if (socket.valid() && socket.stopBlocking() && connectBy(socket.m_handle, socket.m_shutdownWake, *candidate, deadline)) {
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
    if (listening.valid() && !openWake(listening.m_wake)) {
        return {};
    }
    return listening;
}

bool Socket::valid() const
{
    return m_handle != NO_HANDLE;
}

bool Socket::readable(std::chrono::milliseconds timeout) const
{
    // The socket and its wakes: its own and, on Windows, the shutdown's
    PollEntry entries[] = { { m_handle, POLL_READABLE, 0 }, { m_wake, POLL_READABLE, 0 }, { m_shutdownWake, POLL_READABLE, 0 } };
    size_t count = 1;
    if (m_wake != NO_HANDLE) {
        ++count;
    }
    if (m_shutdownWake != NO_HANDLE) {
        ++count;
    }
    if (pollEntries(entries, count, static_cast<int>(timeout.count())) <= 0) {
        return false;
    }
    if (entries[1].revents != 0) {
        drainWake(m_wake);
    }
    // Bytes, the stream's end or a shutdown, which the next receive reports; not a wake
    return entries[0].revents != 0 || entries[2].revents != 0;
}

Socket Socket::accept() const
{
    Handle client = NO_HANDLE;
    do {
        client = ::accept(m_handle, nullptr, nullptr);
    } while (client == NO_HANDLE && interrupted());
    Socket accepted(client);
    if (accepted.valid() && !accepted.stopBlocking()) {
        return Socket();
    }
    return accepted;
}

bool Socket::send(const void* data, size_t size)
{
    const auto* bytes = static_cast<const char*>(data);
    while (size > 0) {
        const auto sent = ::send(m_handle, bytes, static_cast<int>(std::min(size, MAX_CHUNK)), SEND_FLAGS);
        if (sent <= 0) {
            if (sent < 0 && readyToRetry(m_handle, m_shutdownWake, Readiness::Writable, NO_DEADLINE)) {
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
        const auto received = ::recv(m_handle, bytes, static_cast<int>(std::min(size, MAX_CHUNK)), 0);
        if (received <= 0) {
            if (received < 0 && readyToRetry(m_handle, m_shutdownWake, Readiness::Readable, deadline)) {
                continue;
            }
            return false;
        }
        bytes += received;
        size -= static_cast<size_t>(received);
    }
    return true;
}

// Wakes last, so a woken call fails at once
void Socket::shutdown()
{
    ::shutdown(m_handle, SHUTDOWN_BOTH);
    signalWake(m_shutdownWake);
}

void Socket::wake()
{
    signalWake(m_wake);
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

bool Socket::stopBlocking()
{
    setNonBlocking(m_handle);
    if (SHUTDOWN_NEEDS_WAKE && !openWake(m_shutdownWake)) {
        return false;
    }
    return openWake(m_wake);
}

} // namespace gfx::backend::remote::transport::tcp
