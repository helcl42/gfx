#ifndef GFX_BACKEND_REMOTE_TRANSPORT_BLOCKING_WEB_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_BLOCKING_WEB_SOCKET_H

#include "Transport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

bool pageIsCrossOriginIsolated();
// In a cross-origin isolated page: a worker holds the socket, and a call waits on memory it shares, without yielding
std::unique_ptr<Transport> connectBlockingWebSocket(const std::string& url, Deadline deadline);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_BLOCKING_WEB_SOCKET_H
