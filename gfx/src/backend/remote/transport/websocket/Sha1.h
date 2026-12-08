#ifndef GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_SHA1_H
#define GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_SHA1_H

#include <array>
#include <cstdint>
#include <string>

namespace gfx::backend::remote::transport::websocket {

// For the WebSocket upgrade's Sec-WebSocket-Accept
std::array<uint8_t, 20> sha1(const std::string& message);

} // namespace gfx::backend::remote::transport::websocket

#endif // GFX_BACKEND_REMOTE_TRANSPORT_WEBSOCKET_SHA1_H
