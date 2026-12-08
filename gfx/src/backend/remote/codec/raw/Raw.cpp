#include "Raw.h"

#include <cstring>

namespace gfx::backend::remote::codec::raw {

Encoder::Encoder(const Layout& layout)
    : m_size(layout.size)
{
}

std::span<const uint8_t> Encoder::encode(const uint8_t* data)
{
    return { data, m_size };
}

Decoder::Decoder(const Layout& layout)
    : m_bytes(layout.size)
{
}

std::span<const uint8_t> Decoder::decode(std::span<const uint8_t> encoded)
{
    if (encoded.size() != m_bytes.size()) {
        return {};
    }
    std::memcpy(m_bytes.data(), encoded.data(), encoded.size());
    return m_bytes;
}

} // namespace gfx::backend::remote::codec::raw
