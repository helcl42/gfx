#ifndef GFX_BACKEND_REMOTE_HANDSHAKE_H
#define GFX_BACKEND_REMOTE_HANDSHAKE_H

#include "Transport.h"

#include <cstdint>

namespace gfx::backend::remote {

// Structs cross the wire as raw bytes, so before any command the client shows it was built with the same
// protocol version and struct layout; a different gfx.h or ABI would otherwise corrupt every call silently
enum class Greeting {
    Accepted,
    Refused,
    Lost,
};

uint64_t layoutFingerprint();

Greeting greetServer(Transport& transport);
Greeting greetClient(Transport& transport);

} // namespace gfx::backend::remote

#endif // GFX_BACKEND_REMOTE_HANDSHAKE_H
