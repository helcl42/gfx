#ifndef GFX_BACKEND_REMOTE_CODEC_IDECODER_H
#define GFX_BACKEND_REMOTE_CODEC_IDECODER_H

#include <cstdint>
#include <span>

namespace gfx::backend::remote::codec {

class IDecoder {
public:
    virtual ~IDecoder() = default;

    // Gives layout.size bytes; empty for bytes that do not decode. The returned bytes stay valid until the next call
    virtual std::span<const uint8_t> decode(std::span<const uint8_t> encoded) = 0;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_IDECODER_H
