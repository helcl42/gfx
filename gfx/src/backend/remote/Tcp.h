#ifndef GFX_BACKEND_REMOTE_TCP_H
#define GFX_BACKEND_REMOTE_TCP_H

#include "Transport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote {

// location is "host:port", with an IPv6 host in brackets
std::unique_ptr<Transport> connectTcp(const std::string& location);
std::unique_ptr<Listener> listenTcp(const std::string& location);

} // namespace gfx::backend::remote

#endif // GFX_BACKEND_REMOTE_TCP_H
