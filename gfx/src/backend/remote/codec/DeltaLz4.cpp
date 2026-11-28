#include "DeltaLz4.h"

#include <lz4.h>

#include <cstring>

namespace gfx::backend::remote::codec {

DeltaLz4Encoder::DeltaLz4Encoder(const FrameLayout& layout)
    : m_previous(size_t{ layout.bytesPerRow } * layout.height)
    , m_delta(m_previous.size())
    , m_packed(static_cast<size_t>(LZ4_compressBound(static_cast<int>(m_delta.size()))))
{
}

std::span<const uint8_t> DeltaLz4Encoder::encode(const uint8_t* pixels)
{
    for (size_t i = 0; i < m_delta.size(); ++i) {
        m_delta[i] = pixels[i] ^ m_previous[i];
    }
    std::memcpy(m_previous.data(), pixels, m_previous.size());
    const int packedSize = LZ4_compress_default(reinterpret_cast<const char*>(m_delta.data()), reinterpret_cast<char*>(m_packed.data()), static_cast<int>(m_delta.size()), static_cast<int>(m_packed.size()));
    return { m_packed.data(), static_cast<size_t>(packedSize > 0 ? packedSize : 0) };
}

DeltaLz4Decoder::DeltaLz4Decoder(const FrameLayout& layout)
    : m_delta(size_t{ layout.bytesPerRow } * layout.height)
{
}

bool DeltaLz4Decoder::decode(const uint8_t* bytes, size_t size, uint8_t* pixels)
{
    const int unpacked = LZ4_decompress_safe(reinterpret_cast<const char*>(bytes), reinterpret_cast<char*>(m_delta.data()), static_cast<int>(size), static_cast<int>(m_delta.size()));
    if (unpacked != static_cast<int>(m_delta.size())) {
        return false;
    }
    for (size_t i = 0; i < m_delta.size(); ++i) {
        pixels[i] ^= m_delta[i];
    }
    return true;
}

} // namespace gfx::backend::remote::codec
