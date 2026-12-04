#include "Fence.h"

#include "../util/Utils.h"

#include "common/Timeout.h"

#include <chrono>

namespace gfx::backend::webgpu::core {

Fence::Fence(bool signaled)
    : m_signaled(signaled)
{
}

bool Fence::isSignaled() const
{
    return wait(0);
}

void Fence::signal()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_signaled = true;
    m_changed.notify_all();
}

void Fence::reset()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_signaled = false;
    m_pendingWork = {};
}

bool Fence::wait(uint64_t timeoutNs) const
{
    const auto start = std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> lock(m_mutex);
    // Wait for a host signal or a submission, which another thread may still make
    const auto signalable = [this] { return m_signaled || m_pendingWork.id != 0; };
    if (!gfx::common::waitFor(m_changed, lock, timeoutNs, signalable)) {
        return false;
    }
    if (m_signaled) {
        return true;
    }

    // Unlock so other threads can signal and submit meanwhile
    const WGPUInstance instance = m_instance;
    const WGPUFuture future = m_pendingWork;
    lock.unlock();
    return waitForFuture(instance, future, gfx::common::remainingNs(start, timeoutNs));
}

void Fence::signalOnCompletion(WGPUQueue queue, WGPUInstance instance)
{
#ifdef __EMSCRIPTEN__
    // The web cannot block on the GPU, so signal at submit
    (void)queue;
    (void)instance;
    signal();
#else
    std::lock_guard<std::mutex> lock(m_mutex);
    m_instance = instance;
    m_pendingWork = queueWorkDoneFuture(queue);
    m_changed.notify_all();
#endif
}

} // namespace gfx::backend::webgpu::core
