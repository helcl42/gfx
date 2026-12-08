#ifndef GFX_BACKEND_REMOTE_CODEC_IENCODER_H
#define GFX_BACKEND_REMOTE_CODEC_IENCODER_H

#include <cstdint>
#include <span>

namespace gfx::backend::remote::codec {

class IEncoder {
public:
    virtual ~IEncoder() = default;

    // Takes layout.size bytes; empty when it fails. The returned bytes stay valid until the next call, and no longer than data
    virtual std::span<const uint8_t> encode(const uint8_t* data) = 0;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_IENCODER_H
