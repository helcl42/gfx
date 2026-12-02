#include "DeltaLz4.h"

#include <lz4.h>

#include <cstring>

namespace gfx::backend::remote::codec {

DeltaLz4Encoder::DeltaLz4Encoder(const Layout& layout)
    : m_previous(layout.size)
    , m_delta(m_previous.size())
    , m_packed(static_cast<size_t>(LZ4_compressBound(static_cast<int>(m_delta.size()))))
{
}

std::span<const uint8_t> DeltaLz4Encoder::encode(const uint8_t* data)
{
    for (size_t i = 0; i < m_delta.size(); ++i) {
        m_delta[i] = data[i] ^ m_previous[i];
    }
    std::memcpy(m_previous.data(), data, m_previous.size());
    const int packedSize = LZ4_compress_default(reinterpret_cast<const char*>(m_delta.data()), reinterpret_cast<char*>(m_packed.data()), static_cast<int>(m_delta.size()), static_cast<int>(m_packed.size()));
    return { m_packed.data(), static_cast<size_t>(packedSize > 0 ? packedSize : 0) };
}

DeltaLz4Decoder::DeltaLz4Decoder(const Layout& layout)
    : m_delta(layout.size)
    , m_bytes(m_delta.size())
{
}

std::span<const uint8_t> DeltaLz4Decoder::decode(std::span<const uint8_t> encoded)
{
    const int unpacked = LZ4_decompress_safe(reinterpret_cast<const char*>(encoded.data()), reinterpret_cast<char*>(m_delta.data()), static_cast<int>(encoded.size()), static_cast<int>(m_delta.size()));
    if (unpacked != static_cast<int>(m_delta.size())) {
        return {};
    }
    for (size_t i = 0; i < m_bytes.size(); ++i) {
        m_bytes[i] ^= m_delta[i];
    }
    return m_bytes;
}

} // namespace gfx::backend::remote::codec
