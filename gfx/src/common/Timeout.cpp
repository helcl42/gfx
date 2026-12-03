#include "Timeout.h"

#include <algorithm>

namespace gfx::common {

std::chrono::steady_clock::time_point deadlineAfter(uint64_t timeoutNs)
{
    const auto now = std::chrono::steady_clock::now();
    const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::time_point::max() - now);
    if (timeoutNs >= static_cast<uint64_t>(left.count())) {
        return std::chrono::steady_clock::time_point::max();
    }
    return now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::nanoseconds(timeoutNs));
}

uint64_t remainingNs(std::chrono::steady_clock::time_point start, uint64_t timeoutNs)
{
    if (timeoutNs == UINT64_MAX) {
        return UINT64_MAX;
    }
    const auto elapsedNs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
    return timeoutNs - std::min(elapsedNs, timeoutNs);
}

} // namespace gfx::common
