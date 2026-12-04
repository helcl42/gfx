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
    : m_bytes(layout.size)
{
}

std::span<const uint8_t> RawDecoder::decode(std::span<const uint8_t> encoded)
{
    if (encoded.size() != m_bytes.size()) {
        return {};
    }
    std::memcpy(m_bytes.data(), encoded.data(), encoded.size());
    return m_bytes;
}

} // namespace gfx::backend::remote::codec
