#include "Server.h"

#include "Dispatch.h"

#include <cstdint>

namespace gfx::backend::remote::server {

void Server::waitFence(GfxFence fence, uint64_t timeoutNs)
{
    wait([fence] { return gfxFenceWait(fence, 0); }, timeoutNs);
}

void Server::waitSemaphore(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs)
{
    wait([semaphore, value] { return gfxSemaphoreWait(semaphore, value, 0); }, timeoutNs);
}

} // namespace gfx::backend::remote::server
