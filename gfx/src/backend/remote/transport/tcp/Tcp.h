#ifndef GFX_BACKEND_REMOTE_TRANSPORT_TCP_TCP_H
#define GFX_BACKEND_REMOTE_TRANSPORT_TCP_TCP_H

#include "../IListener.h"
#include "../ITransport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport::tcp {

// location is "host:port", with an IPv6 host in brackets
std::unique_ptr<ITransport> connect(const std::string& location, Deadline deadline);
std::unique_ptr<IListener> listen(const std::string& location);

} // namespace gfx::backend::remote::transport::tcp

#endif // GFX_BACKEND_REMOTE_TRANSPORT_TCP_TCP_H
