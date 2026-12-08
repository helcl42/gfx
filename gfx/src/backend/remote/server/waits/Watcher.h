#ifndef GFX_BACKEND_REMOTE_SERVER_WAITS_WATCHER_H
#define GFX_BACKEND_REMOTE_SERVER_WAITS_WATCHER_H

#include "../../transport/Deadline.h"

#include <gfx/gfx.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

namespace gfx::backend::remote::server::waits {

// A fence or semaphore wait on a thread of its own, which calls wake once it ends. Destroying the watch stops the
// wait, so what it watches must outlive it
class Watch {
public:
    // wait waits for what is watched, up to its timeout in nanoseconds
    Watch(std::function<GfxResult(uint64_t)> wait, transport::Deadline deadline, std::function<void()> wake);
    ~Watch();

    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

    // None while the wait runs
    std::optional<GfxResult> result() const;
    // Waits for the wait to end
    GfxResult await();

private:
    void run(const std::function<GfxResult(uint64_t)>& wait, transport::Deadline deadline, const std::function<void()>& wake);

    std::atomic<bool> m_stopping{};
    std::atomic<bool> m_ended{};
    // Written before m_ended is set
    GfxResult m_result{};
    // Last, so it starts once the rest is set
    std::thread m_thread;
};

// Starts watches that wake the server's thread when they end
class Watcher {
public:
    explicit Watcher(std::function<void()> wake);

    // Each ends once what it watches signals, or with TIMEOUT at the deadline
    std::unique_ptr<Watch> watchFence(GfxFence fence, transport::Deadline deadline);
    std::unique_ptr<Watch> watchSemaphore(GfxSemaphore semaphore, uint64_t value, transport::Deadline deadline);

private:
    std::function<void()> m_wake;
};

} // namespace gfx::backend::remote::server::waits

#endif // GFX_BACKEND_REMOTE_SERVER_WAITS_WATCHER_H
