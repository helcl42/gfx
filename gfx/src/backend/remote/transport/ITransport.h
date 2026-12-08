#ifndef GFX_BACKEND_REMOTE_TRANSPORT_ITRANSPORT_H
#define GFX_BACKEND_REMOTE_TRANSPORT_ITRANSPORT_H

#include "Deadline.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gfx::backend::remote::transport {

// With it, readable waits until bytes, the end of the stream or a wake come
inline constexpr std::chrono::milliseconds NO_TIMEOUT{ -1 };

// A reliable, ordered byte stream between the client and the server
class ITransport {
public:
    virtual ~ITransport() = default;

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
    virtual bool open() = 0;
};

// Receives size bytes into bytes, which grows only as they arrive, however many the other end claims to send
bool receiveBytes(ITransport& transport, std::vector<uint8_t>& bytes, size_t size);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_ITRANSPORT_H
