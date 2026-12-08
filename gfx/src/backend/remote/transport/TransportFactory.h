#ifndef GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_FACTORY_H
#define GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_FACTORY_H

#include "Address.h"
#include "IListener.h"
#include "ITransport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport {

// Each transport adds its scheme to both: tcp://host:port, ws://host:port, loopback://name within this process. Null
// when the address cannot be reached or served. openTransport gives up at the deadline, which the stream keeps until cleared
std::unique_ptr<ITransport> openTransport(const std::string& address, Deadline deadline = NO_DEADLINE);
std::unique_ptr<IListener> openListener(const std::string& address);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_TRANSPORT_FACTORY_H
