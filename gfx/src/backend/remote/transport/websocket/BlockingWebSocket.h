#ifndef GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_BLOCKING_WEB_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_BLOCKING_WEB_SOCKET_H

#include "../ITransport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport::websocket {

bool pageIsCrossOriginIsolated();
// In a cross-origin isolated page: a worker holds the socket, and a call waits on memory it shares, without yielding
std::unique_ptr<ITransport> connectBlocking(const std::string& url, Deadline deadline);

} // namespace gfx::backend::remote::transport::websocket

#endif // GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_BLOCKING_WEB_SOCKET_H
