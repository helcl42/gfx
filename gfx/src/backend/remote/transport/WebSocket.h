#ifndef GFX_BACKEND_REMOTE_TRANSPORT_WEB_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_WEB_SOCKET_H

#include "Transport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

// ws://host:port[/path]; wss:// only in a browser, where a cross-origin isolated page waits without yielding
std::unique_ptr<Transport> connectWebSocket(const std::string& url, Deadline deadline);
// location is "host:port"; not in a browser
std::unique_ptr<Listener> listenWebSocket(const std::string& location);

// The Sec-WebSocket-Accept answer to a Sec-WebSocket-Key
std::string webSocketAccept(const std::string& key);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_WEB_SOCKET_H
