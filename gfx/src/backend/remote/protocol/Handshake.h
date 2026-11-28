#ifndef GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H
#define GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H

#include "backend/remote/transport/Transport.h"

#include <cstdint>

namespace gfx::backend::remote::protocol {

// Structs cross the wire as raw bytes, so before any command the client shows it was built with the same
// protocol version and struct layout; a different gfx.h or ABI would otherwise corrupt every call silently
enum class Greeting {
    Accepted,
    Refused,
    Lost,
};

uint64_t layoutFingerprint();

Greeting greetServer(transport::Transport& transport);
Greeting greetClient(transport::Transport& transport);

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H
