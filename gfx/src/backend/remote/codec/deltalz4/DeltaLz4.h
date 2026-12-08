#ifndef GFX_BACKEND_REMOTE_CODEC_DELTALZ4_DELTA_LZ4_H
#define GFX_BACKEND_REMOTE_CODEC_DELTALZ4_DELTA_LZ4_H

#include "../IDecoder.h"
#include "../IEncoder.h"
#include "../Layout.h"

#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec::deltalz4 {

// XOR with what was encoded last, then LZ4: what stayed the same costs almost nothing
class Encoder : public IEncoder {
public:
    explicit Encoder(const Layout& layout);

    std::span<const uint8_t> encode(const uint8_t* data) override;

private:
    std::vector<uint8_t> m_previous;
    std::vector<uint8_t> m_delta;
    std::vector<uint8_t> m_packed;
};

class Decoder : public IDecoder {
public:
    explicit Decoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    std::vector<uint8_t> m_delta;
    // What was decoded last: the next delta's base
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec::deltalz4

#endif // GFX_BACKEND_REMOTE_CODEC_DELTALZ4_DELTA_LZ4_H
