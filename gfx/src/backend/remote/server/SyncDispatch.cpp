#include "Server.h"

#include "Dispatch.h"

#include <cstdint>

namespace gfx::backend::remote::server {

void Server::waitFence(uint64_t id, uint64_t timeoutNs)
{
    const auto poll = [this, id] {
        const auto fence = m_objects.get<GfxFence>(id);
        return fence ? gfxFenceWait(fence, 0) : GFX_RESULT_ERROR_NOT_FOUND;
    };
    wait(poll, timeoutNs);
}

void Server::waitSemaphore(uint64_t id, uint64_t value, uint64_t timeoutNs)
{
    const auto poll = [this, id, value] {
        const auto semaphore = m_objects.get<GfxSemaphore>(id);
        return semaphore ? gfxSemaphoreWait(semaphore, value, 0) : GFX_RESULT_ERROR_NOT_FOUND;
    };
    wait(poll, timeoutNs);
}

} // namespace gfx::backend::remote::server
