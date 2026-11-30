#include "Raw.h"

#include <cstring>

namespace gfx::backend::remote::codec {

RawEncoder::RawEncoder(const Layout& layout)
    : m_size(layout.size)
{
}

std::span<const uint8_t> RawEncoder::encode(const uint8_t* data)
{
    return { data, m_size };
}

RawDecoder::RawDecoder(const Layout& layout)
    : m_size(layout.size)
{
}

bool RawDecoder::decode(const uint8_t* encoded, size_t size, uint8_t* data)
{
    if (size != m_size) {
        return false;
    }
    std::memcpy(data, encoded, size);
    return true;
}

} // namespace gfx::backend::remote::codec
