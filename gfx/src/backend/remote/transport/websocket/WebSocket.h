#ifndef GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_WEB_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_WEB_SOCKET_H

#include "../IListener.h"
#include "../ITransport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport::websocket {

// ws://host:port[/path]; wss:// only in a browser, where a cross-origin isolated page waits without yielding
std::unique_ptr<ITransport> connect(const std::string& url, Deadline deadline);
// location is "host:port"; not in a browser
std::unique_ptr<IListener> listen(const std::string& location);

// The Sec-WebSocket-Accept answer to a Sec-WebSocket-Key
std::string acceptKey(const std::string& key);

} // namespace gfx::backend::remote::transport::websocket

#endif // GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_WEB_SOCKET_H
