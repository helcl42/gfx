#include "Deadline.h"

#include <algorithm>
#include <limits>

namespace gfx::backend::remote::transport {

int millisecondsUntil(Deadline deadline)
{
    if (deadline == NO_DEADLINE) {
        return -1;
    }
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    return static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(left, 0, std::numeric_limits<int>::max()));
}

} // namespace gfx::backend::remote::transport
