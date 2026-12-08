#include "WebSocket.h"

#include "AsyncifyWebSocket.h"
#include "BlockingWebSocket.h"

namespace gfx::backend::remote::transport::websocket {

// Without yielding where the page allows it, so a frame ends within the browser callback that began it, as WebXR needs
std::unique_ptr<ITransport> connect(const std::string& url, Deadline deadline)
{
    if (pageIsCrossOriginIsolated()) {
        return connectBlocking(url, deadline);
    }
    return connectAsyncify(url, deadline);
}

} // namespace gfx::backend::remote::transport::websocket
