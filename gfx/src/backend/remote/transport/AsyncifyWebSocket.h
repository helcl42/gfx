#ifndef GFX_BACKEND_REMOTE_TRANSPORT_ASYNCIFY_WEB_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_ASYNCIFY_WEB_SOCKET_H

#include "Transport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

// In a browser: a call waits by yielding to the event loop through Asyncify
std::unique_ptr<Transport> connectAsyncifyWebSocket(const std::string& url, Deadline deadline);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_ASYNCIFY_WEB_SOCKET_H
