#ifndef GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_LOOPBACK_H
#define GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_LOOPBACK_H

#include "../IListener.h"
#include "../ITransport.h"

#include <memory>
#include <string>

namespace gfx::backend::remote::transport::loopback {

// Null when no listener holds name
std::unique_ptr<ITransport> connect(const std::string& name);
// Holds name until destroyed; null when another listener holds it
std::unique_ptr<IListener> listen(const std::string& name);

} // namespace gfx::backend::remote::transport::loopback

#endif // GFX_BACKEND_REMOTE_TRANSPORT_LOOPBACK_LOOPBACK_H
