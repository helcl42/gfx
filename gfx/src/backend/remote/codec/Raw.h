#ifndef GFX_BACKEND_REMOTE_CODEC_RAW_H
#define GFX_BACKEND_REMOTE_CODEC_RAW_H

#include "FrameCodec.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace gfx::backend::remote::codec {

// The frame as it is: the reference the other encodings are measured against
class RawEncoder : public FrameEncoder {
public:
    explicit RawEncoder(const FrameLayout& layout);

    std::span<const uint8_t> encode(const uint8_t* pixels) override;

private:
    size_t m_size;
};

class RawDecoder : public FrameDecoder {
public:
    explicit RawDecoder(const FrameLayout& layout);

    bool decode(const uint8_t* bytes, size_t size, uint8_t* pixels) override;

private:
    size_t m_size;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_RAW_H
