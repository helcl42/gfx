#ifndef GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_H
#define GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_H

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gfx::backend::remote::transport {

using Deadline = std::chrono::steady_clock::time_point;
inline constexpr Deadline NO_DEADLINE = Deadline::max();
// With it, readable waits until bytes, the end of the stream or a wake come
inline constexpr std::chrono::milliseconds NO_TIMEOUT{ -1 };

// For a timed wait: rounded up, -1 for no deadline
int millisecondsUntil(Deadline deadline);

// A reliable, ordered byte stream between the client and the server
class Transport {
public:
    virtual ~Transport() = default;

    virtual bool send(const void* data, size_t size) = 0;
    // Blocks until all of size has arrived; false once the stream is closed
    virtual bool receive(void* data, size_t size) = 0;
    // Waits up to timeout for bytes or the end of the stream; false when neither came, or once woken
    virtual bool readable(std::chrono::milliseconds timeout) = 0;
    // Ends a readable on another thread at once, or the next one
    virtual void wake() = 0;
    // Ends the stream for both ends; a receive blocked on another thread returns false
    virtual void close() = 0;
    // Until cleared with NO_DEADLINE, an open or receive still waiting at the deadline returns false
    virtual void setDeadline(Deadline deadline) = 0;
    // Finishes connecting, on the thread that uses the stream, before anything else; false when that fails
    virtual bool open()
    {
        return true;
    }
};

// The server's end: a Transport for each client that connects
class Listener {
public:
    virtual ~Listener() = default;

    // Waits up to timeout for a client to connect; null when none did, or once woken. Slower steps, such as a WebSocket
    // upgrade, wait for the Transport's open() on the client's own thread
    virtual std::unique_ptr<Transport> accept(std::chrono::milliseconds timeout) = 0;
    // Ends an accept on another thread at once, or the next one
    virtual void wake() = 0;
};

// "scheme://location", or a bare location, which is TCP
struct Address {
    std::string scheme;
    std::string location;
};

Address parseAddress(const std::string& address);

// Each transport adds its scheme to both: tcp://host:port, ws://host:port, loopback://name within this process. Null
// when the address cannot be reached or served. openTransport gives up at the deadline, which the stream keeps until cleared
std::unique_ptr<Transport> openTransport(const std::string& address, Deadline deadline = NO_DEADLINE);
std::unique_ptr<Listener> openListener(const std::string& address);

// Receives size bytes into bytes, which grows only as they arrive, however many the other end claims to send
bool receiveBytes(Transport& transport, std::vector<uint8_t>& bytes, size_t size);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_H
