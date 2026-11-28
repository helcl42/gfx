#ifndef GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_H
#define GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_H

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

// A reliable, ordered byte stream between the client and the server
class Transport {
public:
    virtual ~Transport() = default;

    virtual bool send(const void* data, size_t size) = 0;
    // Blocks until all of size has arrived; false once the stream is closed
    virtual bool receive(void* data, size_t size) = 0;
    // Waits up to timeout for bytes or the end of the stream; false when neither came
    virtual bool readable(std::chrono::milliseconds timeout) = 0;
    // Ends the stream for both ends; a receive blocked on another thread returns false
    virtual void close() = 0;
};

// The server's end: a Transport for each client that connects
class Listener {
public:
    virtual ~Listener() = default;

    // Blocks until a client connects; null once listening fails
    virtual std::unique_ptr<Transport> accept() = 0;
};

// "scheme://location", or a bare location, which is TCP
struct Address {
    std::string scheme;
    std::string location;
};

Address parseAddress(const std::string& address);

// Each transport adds its scheme to both: tcp://host:port, ws://host:port. Null when the address cannot be reached or served
std::unique_ptr<Transport> openTransport(const std::string& address);
std::unique_ptr<Listener> openListener(const std::string& address);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_H
