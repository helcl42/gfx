#ifndef GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H
#define GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H

#include "backend/remote/transport/Transport.h"

#include <gfx/gfx.h>

#include <chrono>
#include <cstdint>
#include <string>

namespace gfx::backend::remote::protocol {

// The longest either end waits for the other to connect and greet it
inline constexpr std::chrono::seconds HANDSHAKE_TIMEOUT{ 5 };

// Before any command the client proves the same protocol version and wire layout, which a different gfx.h would
// silently corrupt, and the server's token
enum class Greeting {
    Accepted,
    Refused,
    Unauthorized,
    Lost,
};

uint64_t layoutFingerprint();

// A server with a token refuses any other; one with an empty token takes any client. An accepting server tells the
// client the backend it runs the calls on
Greeting greetServer(transport::Transport& stream, const std::string& token, GfxBackend& serverBackend);
Greeting greetClient(transport::Transport& stream, const std::string& token, GfxBackend backend);

} // namespace gfx::backend::remote::protocol

#endif // GFX_BACKEND_REMOTE_PROTOCOL_HANDSHAKE_H
