#include "Watcher.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace gfx::backend::remote::server::waits {

namespace {

    // The longest a watch waits before it looks whether it was stopped
    constexpr uint64_t SLICE_NS = 100'000'000;

} // namespace

Watch::Watch(std::function<GfxResult(uint64_t)> wait, transport::Deadline deadline, std::function<void()> wake)
    : m_thread([this, wait = std::move(wait), deadline, wake = std::move(wake)] { run(wait, deadline, wake); })
{
}

Watch::~Watch()
{
    m_stopping = true;
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

std::optional<GfxResult> Watch::result() const
{
    if (!m_ended) {
        return std::nullopt;
    }
    return m_result;
}

GfxResult Watch::await()
{
    m_thread.join();
    return m_result;
}

void Watch::run(const std::function<GfxResult(uint64_t)>& wait, transport::Deadline deadline, const std::function<void()>& wake)
{
    GfxResult result = GFX_RESULT_TIMEOUT;
    while (!m_stopping) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            break;
        }
        const auto left = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(deadline - now).count());
        result = wait(std::min(SLICE_NS, left));
        if (result != GFX_RESULT_TIMEOUT) {
            break;
        }
    }
    m_result = result;
    m_ended = true;
    wake();
}

Watcher::Watcher(std::function<void()> wake)
    : m_wake(std::move(wake))
{
}

std::unique_ptr<Watch> Watcher::watchFence(GfxFence fence, transport::Deadline deadline)
{
    return std::make_unique<Watch>([fence](uint64_t timeoutNs) { return gfxFenceWait(fence, timeoutNs); }, deadline, m_wake);
}

std::unique_ptr<Watch> Watcher::watchSemaphore(GfxSemaphore semaphore, uint64_t value, transport::Deadline deadline)
{
    return std::make_unique<Watch>([semaphore, value](uint64_t timeoutNs) { return gfxSemaphoreWait(semaphore, value, timeoutNs); }, deadline, m_wake);
}

} // namespace gfx::backend::remote::server::waits
