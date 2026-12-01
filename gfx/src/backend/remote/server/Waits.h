#ifndef GFX_BACKEND_REMOTE_SERVER_WAITS_H
#define GFX_BACKEND_REMOTE_SERVER_WAITS_H

#include "Answer.h"
#include "Connection.h"
#include "ObjectTable.h"

#include <gfx/gfx.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

namespace gfx::backend::remote::server {

// Fence and semaphore waits, answered once met or timed out while other commands are served: the command that meets
// one may still be on its way, from another of the client's threads
class Waits {
public:
    Waits(ObjectTable& objects, Connection& connection, Answer& answer);

    void waitFence(uint64_t id, uint64_t timeoutNs);
    void waitSemaphore(uint64_t id, uint64_t value, uint64_t timeoutNs);

    bool pending() const;
    // Answers the waits met or timed out
    void poll();
    // Drops the waits of a client that left
    void clear();

private:
    struct PendingWait {
        uint32_t request;
        std::function<GfxResult()> poll;
        std::chrono::steady_clock::time_point deadline;
    };

    // poll is the wait with a zero timeout
    void wait(std::function<GfxResult()> poll, uint64_t timeoutNs);

    ObjectTable& m_objects;
    Connection& m_connection;
    Answer& m_answer;
    std::vector<PendingWait> m_waits;
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_WAITS_H
