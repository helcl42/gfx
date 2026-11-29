#ifndef GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H
#define GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H

#include "backend/remote/transport/Transport.h"

#include <gfx/gfx.h>

#include <cstdint>

namespace gfx::backend::remote::protocol {

// Before any command the client shows it was built with the same protocol version and wire layout; a different
// gfx.h would otherwise corrupt every call silently
enum class Greeting {
    Accepted,
    Refused,
    Lost,
};

uint64_t layoutFingerprint();

// An accepting server tells the client the backend it runs the calls on
Greeting greetServer(transport::Transport& stream, GfxBackend& serverBackend);
Greeting greetClient(transport::Transport& stream, GfxBackend backend);

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H
