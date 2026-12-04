#include "WebSocket.h"

#include "AsyncifyWebSocket.h"
#include "BlockingWebSocket.h"

namespace gfx::backend::remote::transport {

// Without yielding where the page allows it, so a frame ends within the browser callback that began it, as WebXR needs
std::unique_ptr<Transport> connectWebSocket(const std::string& url, Deadline deadline)
{
    if (pageIsCrossOriginIsolated()) {
        return connectBlockingWebSocket(url, deadline);
    }
    return connectAsyncifyWebSocket(url, deadline);
}

} // namespace gfx::backend::remote::transport
