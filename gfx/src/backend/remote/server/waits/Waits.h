#ifndef GFX_BACKEND_REMOTE_SERVER_WAITS_WAITS_H
#define GFX_BACKEND_REMOTE_SERVER_WAITS_WAITS_H

#include "../objects/ObjectTable.h"
#include "../wire/Answer.h"
#include "../wire/Connection.h"
#include "Watcher.h"

#include "../../transport/Deadline.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace gfx::backend::remote::server::waits {

// Fence and semaphore waits, answered once met or timed out while other commands are served: the command that meets
// one may still be on its way, from another of the client's threads
class Waits {
public:
    Waits(objects::ObjectTable& objects, wire::Connection& connection, wire::Answer& answer, Watcher& watcher);

    void waitFence(uint64_t id, uint64_t timeoutNs);
    void waitSemaphore(uint64_t id, uint64_t value, uint64_t timeoutNs);
    // Its waits go on, their watches stopped while it resets
    GfxResult resetFence(uint64_t id);
    // Ends the waits on it with NOT_FOUND, then destroys it
    GfxResult destroyFence(uint64_t id);
    GfxResult destroySemaphore(uint64_t id);

    // Answers the waits that ended
    void poll();
    // Drops the waits of a client that left
    void clear();

private:
    struct PendingWait {
        uint32_t request;
        // The fence's or semaphore's
        uint64_t id;
        transport::Deadline deadline;
        std::unique_ptr<Watch> watch;
    };

    void endWaitsOn(uint64_t id);

    objects::ObjectTable& m_objects;
    wire::Connection& m_connection;
    wire::Answer& m_answer;
    Watcher& m_watcher;
    std::vector<PendingWait> m_waits;
};

} // namespace gfx::backend::remote::server::waits

#endif // GFX_BACKEND_REMOTE_SERVER_WAITS_WAITS_H
