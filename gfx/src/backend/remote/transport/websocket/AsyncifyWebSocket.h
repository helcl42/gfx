#ifndef GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_ASYNCIFY_WEB_SOCKET_H
#define GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_ASYNCIFY_WEB_SOCKET_H

#include "../ITransport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport::websocket {

// In a browser: a call waits by yielding to the event loop through Asyncify
std::unique_ptr<ITransport> connectAsyncify(const std::string& url, Deadline deadline);

} // namespace gfx::backend::remote::transport::websocket

#endif // GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_ASYNCIFY_WEB_SOCKET_H
