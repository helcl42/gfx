#ifndef GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_H
#define GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_H

#include "Transport.h"

#include <memory>
#include <utility>

namespace gfx::backend::remote::transport {

// Both ends of an in-process stream
std::pair<std::unique_ptr<Transport>, std::unique_ptr<Transport>> createLoopback();

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_H
