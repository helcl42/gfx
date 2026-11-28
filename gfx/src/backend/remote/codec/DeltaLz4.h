#ifndef GFX_BACKEND_REMOTE_CODEC_DELTA_LZ4_H
#define GFX_BACKEND_REMOTE_CODEC_DELTA_LZ4_H

#include "FrameCodec.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec {

// XOR with the previous frame, then LZ4: what stayed the same costs almost nothing
class DeltaLz4Encoder : public FrameEncoder {
public:
    explicit DeltaLz4Encoder(const FrameLayout& layout);

    std::span<const uint8_t> encode(const uint8_t* pixels) override;

private:
    std::vector<uint8_t> m_previous;
    std::vector<uint8_t> m_delta;
    std::vector<uint8_t> m_packed;
};

class DeltaLz4Decoder : public FrameDecoder {
public:
    explicit DeltaLz4Decoder(const FrameLayout& layout);

    bool decode(const uint8_t* bytes, size_t size, uint8_t* pixels) override;

private:
    std::vector<uint8_t> m_delta;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_DELTA_LZ4_H
