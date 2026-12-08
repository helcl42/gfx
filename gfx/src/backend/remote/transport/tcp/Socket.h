#ifndef GFX_BACKEND_REMOTE_TRANSPORT_TCP_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_TCP_SOCKET_H

#include "../Deadline.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace gfx::backend::remote::transport::tcp {

// An owned TCP socket; every Windows and POSIX difference lives here
class Socket {
public:
    Socket() = default;
    ~Socket();

    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // Invalid when no address of host accepts by the deadline
    static Socket connect(const std::string& host, const std::string& port, Deadline deadline);
    // Invalid when no address of host binds
    static Socket listen(const std::string& host, const std::string& port);

    bool valid() const;

    // Waits up to timeout for bytes, a client or the stream's end; false when none came, or once woken
    bool readable(std::chrono::milliseconds timeout) const;
    // Invalid when accepting failed
    Socket accept() const;

    // All of size; false when the stream ends or fails, or the deadline passes
    bool send(const void* data, size_t size);
    bool receive(void* data, size_t size, Deadline deadline);
    // Ends both directions, waking calls blocked on other threads
    void shutdown();
    // Ends a readable on another thread at once, or the next one
    void wake();

    void setNoDelay();
    // Probes after idle, then every interval; drops the connection after probes unanswered
    void keepAlive(std::chrono::seconds idle, std::chrono::seconds interval, int probes);
    // Drops the connection once sent data stays unacknowledged for timeout
    void limitRetransmission(std::chrono::seconds timeout);

private:
#ifdef _WIN32
    using Handle = std::uintptr_t; // SOCKET
    static constexpr Handle NO_HANDLE = ~Handle{ 0 }; // INVALID_SOCKET
#else
    using Handle = int;
    static constexpr Handle NO_HANDLE = -1;
#endif

    explicit Socket(Handle handle);

    // Calls then wait in poll, which shutdown ends; opens the wakes
    bool stopBlocking();

    Handle m_handle = NO_HANDLE;
    // Only on Windows, where shutdown alone does not end a wait
    Handle m_shutdownWake = NO_HANDLE;
    // Ends a readable, which drains it
    Handle m_wake = NO_HANDLE;
};

} // namespace gfx::backend::remote::transport::tcp

#endif // GFX_BACKEND_REMOTE_TRANSPORT_TCP_SOCKET_H
