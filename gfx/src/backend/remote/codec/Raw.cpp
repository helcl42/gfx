#include "Raw.h"

#include <cstring>

namespace gfx::backend::remote::codec {

RawEncoder::RawEncoder(const FrameLayout& layout)
    : m_size(size_t{ layout.bytesPerRow } * layout.height)
{
}

std::span<const uint8_t> RawEncoder::encode(const uint8_t* pixels)
{
    return { pixels, m_size };
}

RawDecoder::RawDecoder(const FrameLayout& layout)
    : m_size(size_t{ layout.bytesPerRow } * layout.height)
{
}

bool RawDecoder::decode(const uint8_t* bytes, size_t size, uint8_t* pixels)
{
    if (size != m_size) {
        return false;
    }
    std::memcpy(pixels, bytes, size);
    return true;
}

} // namespace gfx::backend::remote::codec
