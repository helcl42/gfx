#include "TransportFactory.h"

#include "websocket/WebSocket.h"
#ifndef GFX_HAS_EMSCRIPTEN
#include "loopback/Loopback.h"
#include "tcp/Tcp.h"
#endif

#include "common/Logger.h"

namespace gfx::backend::remote::transport {

std::unique_ptr<ITransport> openTransport(const std::string& address, Deadline deadline)
{
    const Address parsed = parseAddress(address);
    if (parsed.scheme == "ws" || parsed.scheme == "wss") {
        return websocket::connect(address, deadline);
    }
#ifndef GFX_HAS_EMSCRIPTEN
    if (parsed.scheme == "tcp") {
        return tcp::connect(parsed.location, deadline);
    }
    if (parsed.scheme == "loopback") {
        return loopback::connect(parsed.location);
    }
#endif
    common::Logger::instance().logError("remote: no transport for {}", address);
    return nullptr;
}

std::unique_ptr<IListener> openListener(const std::string& address)
{
    const Address parsed = parseAddress(address);
#ifndef GFX_HAS_EMSCRIPTEN
    if (parsed.scheme == "tcp") {
        return tcp::listen(parsed.location);
    }
    if (parsed.scheme == "ws") {
        return websocket::listen(parsed.location);
    }
    if (parsed.scheme == "loopback") {
        return loopback::listen(parsed.location);
    }
#endif
    common::Logger::instance().logError("remote server: no transport for {}", address);
    return nullptr;
}

} // namespace gfx::backend::remote::transport
