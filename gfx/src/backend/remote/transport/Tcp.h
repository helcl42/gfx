#ifndef GFX_BACKEND_REMOTE_TRANSPORT_TCP_H
#define GFX_BACKEND_REMOTE_TRANSPORT_TCP_H

#include "Transport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

// location is "host:port", with an IPv6 host in brackets
std::unique_ptr<Transport> connectTcp(const std::string& location, Deadline deadline);
std::unique_ptr<Listener> listenTcp(const std::string& location);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_TCP_H
