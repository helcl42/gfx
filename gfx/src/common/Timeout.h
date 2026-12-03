#ifndef GFX_COMMON_TIMEOUT_H
#define GFX_COMMON_TIMEOUT_H

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

// The API's timeouts: nanoseconds, UINT64_MAX waiting forever
namespace gfx::common {

// timeoutNs from now; time_point::max() past the clock's range, as for UINT64_MAX
std::chrono::steady_clock::time_point deadlineAfter(uint64_t timeoutNs);
// What is left of timeoutNs since start; UINT64_MAX stays infinite
uint64_t remainingNs(std::chrono::steady_clock::time_point start, uint64_t timeoutNs);

// Waits until ready holds or the timeout passes; false when it passed
template <typename Ready>
bool waitFor(std::condition_variable& condition, std::unique_lock<std::mutex>& lock, uint64_t timeoutNs, Ready ready)
{
    const std::chrono::steady_clock::time_point deadline = deadlineAfter(timeoutNs);
    if (deadline == std::chrono::steady_clock::time_point::max()) {
        condition.wait(lock, ready);
        return true;
    }
    return condition.wait_until(lock, deadline, ready);
}

} // namespace gfx::common

#endif // GFX_COMMON_TIMEOUT_H
