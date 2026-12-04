#ifndef GFX_BACKEND_REMOTE_CODEC_DELTA_LZ4_H
#define GFX_BACKEND_REMOTE_CODEC_DELTA_LZ4_H

#include "Codec.h"

#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec {

// XOR with what was encoded last, then LZ4: what stayed the same costs almost nothing
class DeltaLz4Encoder : public Encoder {
public:
    explicit DeltaLz4Encoder(const Layout& layout);

    std::span<const uint8_t> encode(const uint8_t* data) override;

private:
    std::vector<uint8_t> m_previous;
    std::vector<uint8_t> m_delta;
    std::vector<uint8_t> m_packed;
};

class DeltaLz4Decoder : public Decoder {
public:
    explicit DeltaLz4Decoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    std::vector<uint8_t> m_delta;
    // What was decoded last: the next delta's base
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_DELTA_LZ4_H
