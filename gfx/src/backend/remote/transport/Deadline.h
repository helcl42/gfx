#ifndef GFX_BACKEND_REMOTE_TRANSPORT_DEADLINE_H
#define GFX_BACKEND_REMOTE_TRANSPORT_DEADLINE_H

#include <chrono>

namespace gfx::backend::remote::transport {

using Deadline = std::chrono::steady_clock::time_point;
inline constexpr Deadline NO_DEADLINE = Deadline::max();

// For a timed wait: rounded up, -1 for no deadline
int millisecondsUntil(Deadline deadline);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_DEADLINE_H
