#ifndef GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_H
#define GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_H

#include "Transport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

// Null when no listener holds name
std::unique_ptr<Transport> connectLoopback(const std::string& name);
// Holds name until destroyed; null when another listener holds it
std::unique_ptr<Listener> listenLoopback(const std::string& name);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_H
