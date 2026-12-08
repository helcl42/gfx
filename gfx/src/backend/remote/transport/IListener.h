#ifndef GFX_BACKEND_REMOTE_TRANSPORT_ILISTENER_H
#define GFX_BACKEND_REMOTE_TRANSPORT_ILISTENER_H

#include "ITransport.h"

#include <chrono>
#include <memory>

namespace gfx::backend::remote::transport {

// The server's end: an ITransport for each client that connects
class IListener {
public:
    virtual ~IListener() = default;

    // Waits up to timeout for a client to connect; null when none did, or once woken. Slower steps, such as a WebSocket
    // upgrade, wait for the ITransport's open() on the client's own thread
    virtual std::unique_ptr<ITransport> accept(std::chrono::milliseconds timeout) = 0;
    // Ends an accept on another thread at once, or the next one
    virtual void wake() = 0;
};

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_ILISTENER_H
