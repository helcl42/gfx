#ifndef GFX_BACKEND_REMOTE_CODEC_RAW_H
#define GFX_BACKEND_REMOTE_CODEC_RAW_H

#include "Codec.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec {

// The bytes as they are: the reference the other encodings are measured against
class RawEncoder : public Encoder {
public:
    explicit RawEncoder(const Layout& layout);

    std::span<const uint8_t> encode(const uint8_t* data) override;

private:
    size_t m_size;
};

class RawDecoder : public Decoder {
public:
    explicit RawDecoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_RAW_H
